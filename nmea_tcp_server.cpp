#include <arpa/inet.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <iostream>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

enum class LogLevel { SILENT, MINIMAL, VERBOSE };

class NMEA_Reader {
 public:
  NMEA_Reader(const std::string& i2c_bus_path, LogLevel log_level = LogLevel::MINIMAL,
              int i2c_address = 0x10)
      : m_i2c_bus_path(i2c_bus_path),
        m_i2c_address(i2c_address),
        m_log_level(log_level),
        m_stop_streaming(false) {
    open_i2c_bus();
  }

  void start_streaming(int port) {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
      throw std::runtime_error("Socket creation failed");
    }

    // Allow socket reuse
    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt, sizeof(opt))) {
      throw std::runtime_error("setsockopt failed");
    }

    sockaddr_in address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port);

    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) < 0) {
      close(server_fd);
      throw std::runtime_error("Bind failed");
    }

    if (listen(server_fd, 3) < 0) {
      close(server_fd);
      throw std::runtime_error("Listen failed");
    }

    if (m_log_level >= LogLevel::MINIMAL) {
      std::cout << "Server listening on port " << port << std::endl;
    }

    while (!m_stop_streaming) {
      sockaddr_in client_addr;
      socklen_t client_addr_len = sizeof(client_addr);
      int client_socket = accept(server_fd, (struct sockaddr*)&client_addr, &client_addr_len);

      if (client_socket < 0) {
        std::cerr << "Accept failed" << std::endl;
        continue;
      }

      // Log client connection
      if (m_log_level >= LogLevel::MINIMAL) {
        char client_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
        std::cout << "Client connected: " << client_ip << ":" << ntohs(client_addr.sin_port)
                  << std::endl;
      }

      std::thread streaming_thread([this, client_socket, client_addr]() {
        try {
          stream_nmea(client_socket);
        } catch (const std::exception& e) {
          if (m_log_level >= LogLevel::MINIMAL) {
            char client_ip[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
            std::cerr << "Streaming error for " << client_ip << ": " << e.what() << std::endl;
          }
        }
        close(client_socket);
      });
      streaming_thread.detach();
    }

    close(server_fd);
  }

  void stop() { m_stop_streaming = true; }

 private:
  void open_i2c_bus() {
    m_i2c_fd = open(m_i2c_bus_path.c_str(), O_RDWR);
    if (m_i2c_fd < 0) {
      throw std::runtime_error("Could not open I2C bus: " + m_i2c_bus_path);
    }

    if (ioctl(m_i2c_fd, I2C_SLAVE, m_i2c_address) < 0) {
      close(m_i2c_fd);
      throw std::runtime_error("Could not set I2C slave address");
    }

    if (m_log_level >= LogLevel::MINIMAL) {
      std::cout << "Opened I2C bus: " << m_i2c_bus_path << " with address 0x" << std::hex
                << m_i2c_address << std::dec << std::endl;
    }
  }

  std::string read_nmea_message() {
    std::string message;
    uint8_t byte;

    // Find start of message ($)
    do {
      read(m_i2c_fd, &byte, 1);
    } while (byte != '$');
    message += byte;

    // Read until carriage return
    while (true) {
      read(m_i2c_fd, &byte, 1);
      if (byte == '\r') break;
      if (byte != '\n') {
        message += byte;
      }
    }

    message += "\r\n";

    if (m_log_level == LogLevel::VERBOSE) {
      std::cout << "NMEA Sentence: " << message;
    }

    return message;
  }

  void stream_nmea(int client_socket) {
    while (!m_stop_streaming) {
      try {
        std::string nmea_sentence = read_nmea_message();

        // Non-blocking check if socket is ready for writing
        fd_set write_fds;
        struct timeval timeout;
        FD_ZERO(&write_fds);
        FD_SET(client_socket, &write_fds);

        timeout.tv_sec = 1;
        timeout.tv_usec = 0;

        int ready = select(client_socket + 1, NULL, &write_fds, NULL, &timeout);

        if (ready > 0) {
          ssize_t bytes_sent =
              send(client_socket, nmea_sentence.c_str(), nmea_sentence.length(), MSG_NOSIGNAL);

          if (bytes_sent < 0) {
            if (errno == EPIPE || errno == ECONNRESET) {
              // Client disconnected
              if (m_log_level >= LogLevel::MINIMAL) {
                std::cout << "Client disconnected" << std::endl;
              }
              break;
            }
            throw std::runtime_error("Send failed");
          }
        }
      } catch (const std::exception& e) {
        if (m_log_level >= LogLevel::MINIMAL) {
          std::cerr << "Streaming error: " << e.what() << std::endl;
        }
        break;
      }
    }
  }

  std::string m_i2c_bus_path;
  int m_i2c_address;
  int m_i2c_fd;
  LogLevel m_log_level;
  std::atomic<bool> m_stop_streaming;
};

int main(int argc, char* argv[]) {
  // Default values
  std::string i2c_bus_path = "/dev/i2c-1";
  int port = 5000;
  LogLevel log_level = LogLevel::MINIMAL;

  // Parse command-line arguments
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg == "-b" || arg == "--bus") {
      if (i + 1 < argc) i2c_bus_path = argv[++i];
    } else if (arg == "-p" || arg == "--port") {
      if (i + 1 < argc) port = std::stoi(argv[++i]);
    } else if (arg == "-l" || arg == "--log") {
      if (i + 1 < argc) {
        std::string log_arg = argv[++i];
        if (log_arg == "silent")
          log_level = LogLevel::SILENT;
        else if (log_arg == "verbose")
          log_level = LogLevel::VERBOSE;
        // default is MINIMAL
      }
    }
  }

  try {
    NMEA_Reader reader(i2c_bus_path, log_level);
    reader.start_streaming(port);
  } catch (const std::exception& e) {
    std::cerr << "Error: " << e.what() << std::endl;
    return 1;
  }

  return 0;
}