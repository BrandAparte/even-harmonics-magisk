#!/system/bin/sh
until [ "$(getprop sys.boot_completed)" = "1" ]; do
  sleep 2
done
sleep 5

{
  echo "=== EvenHarmonics Library Check ==="
  dumpsys media.audio_flinger | grep -B2 -A8 -i "even_harmonics\|EvenHarmonics"
  echo "=== Volume Listener Check (Should be empty) ==="
  dumpsys media.audio_flinger | grep -iE "volume_listener|music_helper"
  echo "=== Failed Effects Check ==="
  dumpsys media.audio_flinger | grep -B2 -A6 "NOT loaded"
} > /sdcard/evenharmonics_check.log
