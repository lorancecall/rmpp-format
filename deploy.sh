#!/bin/sh
# Development install over ssh (default host alias "rmpp"), then restart xochitl.
#   sh deploy.sh [HOST]            install build/librmpp-format.so
#   sh deploy.sh [HOST] --remove   take it out again
#   sh deploy.sh [HOST] --probe build/NAME.so [ARG]   run a development probe in the running xochitl (no restart)
# Never `systemctl stop xochitl`. reset-failed before restarts (xochitl reboots the tablet after 4 restarts / 10 min).
set -e
cd "$(dirname "$0")"
HOST=${1:-rmpp}
case "$2" in
--remove)
  ssh "$HOST" 'mount -o remount,rw / && rm -f /usr/lib/rmpp-preload.d/50-rmpp-format.so && rm -rf /usr/lib/rmpp-format
    sync; systemctl reset-failed xochitl; systemctl restart xochitl; sleep 8; mount -o remount,ro / || echo "WARN: root still rw"'
  exit 0 ;;
--probe)
  n=$(basename "$3" .so)-$(date +%s).so   # new name each time: dlopen caches by path
  ssh "$HOST" 'mkdir -p /tmp/rmpp-format-dev'
  scp -q "$3" "$HOST":/tmp/rmpp-format-dev/$n
  # never right after a (re)start: the probe would run before xochitl's QML types exist
  ssh "$HOST" 'age=$(( $(date +%s) - $(stat -c %Y /proc/$(pidof xochitl | cut -d" " -f1)) )); [ $age -ge 30 ] || { echo "xochitl up only ${age}s, try later"; exit 1; }'
  ssh "$HOST" "echo 'load /tmp/rmpp-format-dev/$n $4' > /tmp/rmpp-format-dev/cmd; sleep 3; journalctl -u xochitl --since -10s --no-pager | grep -a 'probe\]\|rmpp-format\]' | sed 's/.*\]: //'"
  exit 0 ;;
esac
scp -q build/librmpp-format.so "$HOST":/home/root/librmpp-format.so
ssh "$HOST" 'set -e
mount -o remount,rw /
mkdir -p /usr/lib/rmpp-format
cp /home/root/librmpp-format.so /usr/lib/rmpp-format/librmpp-format.so.new
mv /usr/lib/rmpp-format/librmpp-format.so.new /usr/lib/rmpp-format/librmpp-format.so
rm /home/root/librmpp-format.so
ln -sf /usr/lib/rmpp-format/librmpp-format.so /usr/lib/rmpp-preload.d/50-rmpp-format.so
sync; systemctl reset-failed xochitl || true; systemctl restart xochitl; sleep 8
mount -o remount,ro / || echo "WARN: root still rw"
systemctl is-active xochitl'
