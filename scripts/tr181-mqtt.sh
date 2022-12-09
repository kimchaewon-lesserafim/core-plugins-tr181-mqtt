#!/bin/sh
[ -f /etc/environment ] && source /etc/environment
ulimit -c ${ULIMIT_CONFIGURATION:0}

case $1 in
    start|boot)
        source /etc/environment
        tr181-mqtt -D
        ;;
    stop)
        if [ -f /var/run/tr181-mqtt.pid ]; then
            kill `cat /var/run/tr181-mqtt.pid`
        fi
        ;;
    debuginfo)
        ubus-cli "MQTT.?"
        ;;
    restart)
        $0 stop
        $0 start
        ;;
    log)
        echo "TODO log tr181 mqtt client"
        ;;
    *)
        echo "Usage : $0 [start|boot|stop|debuginfo|log]"
        ;;
esac
