#!/bin/sh
# Development install over ssh (default host alias "rmpp"). Install the rmpp-format package first (it sets up
# /usr/lib/rmpp/rmpp-format and the preload link); this replaces its library with build/librmpp-format.so.
#   sh deploy.sh [HOST]                                install build/librmpp-format.so and restart xochitl
#   sh deploy.sh [HOST] --probe build/NAME.so [ARG]    run a probe in the running xochitl (DEV=1 build only)
# Never `systemctl stop xochitl` (it powers the Paper Pro off); reset-failed before restarts.
set -e
cd "$(dirname "$0")"
HOST=${1:-rmpp}
D=/usr/lib/rmpp/rmpp-format
case "$2" in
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
ssh "$HOST" "set -e
[ -L /usr/lib/rmpp/preload.d/50-rmpp-format.so ] || { echo 'install the rmpp-format package first'; exit 1; }
mount -o remount,rw /
cp /home/root/librmpp-format.so $D/librmpp-format.so.new
mv -f $D/librmpp-format.so $D/librmpp-format.so.old
mv -f $D/librmpp-format.so.new $D/librmpp-format.so
rm /home/root/librmpp-format.so
sync
mount -o remount,ro / || echo 'note: / stays read-write until xochitl restarts'
systemctl reset-failed xochitl || true
if [ -x /usr/lib/rmpp/restart ]; then /usr/lib/rmpp/restart; else systemctl restart xochitl; fi
sleep 8; systemctl is-active xochitl"
