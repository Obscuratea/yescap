#!/bin/bash
# Run by systemd each time the app's service ends. Unexpected endings are written to
# ~/.local/state/NAME/closed.log and shown as a notification, so they never go unnoticed.
#   closed.sh NAME            called by the service, which describes the ending in its environment
#   closed.sh --tell ...      the slow part, run separately so that it can't hold up a restart
export LC_ALL=C.UTF-8

if [ "$1" = --tell ]; then
    name=$2 log=$3 why=$4 crashed=$5 since=$6
    if [ "$crashed" = yes ]; then
        # The crash dump is written a moment after the app is gone.
        for _ in {1..15}; do
            trace=$(coredumpctl info -1 --no-pager --since "@$since" "COREDUMP_USER_UNIT=$name.service" 2>/dev/null) && break
            sleep 1
        done
        { echo "--- where it crashed"
          if [ -n "$trace" ]; then awk '/Stack trace of thread/ && n++ {exit} n && NF' <<<"$trace"; else echo "no crash dump was found"; fi
          echo; } >>"$log"
    fi
    # Give the desktop time to end first, if this was the start of a logout, and yesbar time to come back: it shows the notifications.
    sleep 4
    systemctl --user is-active -q graphical-session.target || exit 0
    if systemctl --user is-active -q "$name.service"; then now="It was started again."; else now="It is not running now."; fi
    owned() { busctl --user call org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus NameHasOwner s org.freedesktop.Notifications 2>/dev/null | grep -q true; }
    for _ in {1..10}; do owned && break; sleep 1; done
    if owned; then
        answer=$(notify-send -a "$name" -i dialog-warning -u critical -A log="Open the log" "$name closed unexpectedly" "$why. $now")
    elif command -v kdialog >/dev/null; then
        # yesbar itself is gone for good. One window is enough, however often it crashed before.
        exec 9>"$log.lock"
        flock -n 9 || exit 0
        kdialog --title "$name" --yes-label "Open the log" --no-label Close --warningyesno "$name closed unexpectedly: $why. $now" && answer=log
    fi
    [ "$answer" = log ] && xdg-open "$log"
    exit 0
fi

name=$1
crashed=no
case "$EXIT_CODE/$EXIT_STATUS" in
    exited/0) exit 0 ;;   # handed over to a copy that was already running
    exited/70) why="It quit by itself, without a crash" ;;
    exited/*) why="It gave up with error code $EXIT_STATUS" ;;
    killed/TERM | killed/INT | killed/HUP)
        # Stopping or restarting the service, and logging out, end it this way too.
        [ "$(systemctl --user show -P Job "$name.service")" != 0 ] && [ -n "$(systemctl --user show -P Job "$name.service")" ] && exit 0
        why="Another program told it to stop (SIG$EXIT_STATUS)" ;;
    killed/KILL) why="It was killed, by another program or because memory ran out (SIGKILL)" ;;
    killed/* | dumped/*) why="It crashed (SIG$EXIT_STATUS)"; crashed=yes ;;
    *) why="It did not start ($SERVICE_RESULT)" ;;
esac

dir=${XDG_STATE_HOME:-$HOME/.local/state}/$name
log=$dir/closed.log
mkdir -p "$dir"
[ -f "$log" ] && tail -n 1000 "$log" >"$log.new" && mv "$log.new" "$log"
{ echo "=== $(date '+%Y-%m-%d %I:%M:%S %p')  $why"
  systemctl --user is-active -q graphical-session.target || echo "The desktop was closing at the time."
  echo "--- its last messages"
  journalctl --user --no-pager -o cat -n 25 "_SYSTEMD_INVOCATION_ID=$INVOCATION_ID" 2>/dev/null
  echo; } >>"$log"
systemctl --user is-active -q graphical-session.target || exit 0
systemd-run --user --collect --quiet --description="$name closed unexpectedly" "$0" --tell "$name" "$log" "$why" "$crashed" "$(($(date +%s) - 10))"
