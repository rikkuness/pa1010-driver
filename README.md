# PA1010D GPS Driver

## Installing 
You can grab the latest built Debian package from the package registry here https://gitlab.com/robco-industries/positioning-server/-/packages . All packages are built only for ARM64 and designed for use on Raspberry Pi, for other platforms please build from source.

Once installed you can enable the service to run at startup with `sudo systemctl enable nmea_tcp_server.service` and start it right away with `systemctl start nmea_tcp_server.service`. Logs will be output to journald and can be viewed with `journalctl -fu nmea_tcp_server.service`.

The default log level is verbose and may be _too_ verbose as it logs each NMEA sentence, you can reduce this by editing the flags in `/etc/systemd/system/multi-user.target.wants/nmea_tcp_server.service`

## Usage
Once the server is running, connecting to the TCP port (default :5000) will cause the service to connect to the PA1010D and start reading off NMEA sentences and streaming them over the socket. The default port can be adjusted in the systemd file.

## Building From Source

Running `make` will build everything including the deb file etc, if you just want to build the binary you can:
```
make nmea_tcp_server
```
