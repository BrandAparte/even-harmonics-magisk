#!/system/bin/sh
until [ "$(getprop sys.boot_completed)" = "1" ]; do
  sleep 2
done
sleep 3

MODDIR=${0%/*}
mkdir -p /dev/evenharmonics_tmp/lib /dev/evenharmonics_tmp/lib64

if [ ! -s /dev/evenharmonics_tmp/lib/libevenharmonics.so ]; then
  cp -f "$MODDIR/system/vendor/lib/soundfx/libevenharmonics.so" /dev/evenharmonics_tmp/lib/libevenharmonics.so
  cp -f "$MODDIR/system/vendor/lib64/soundfx/libevenharmonics.so" /dev/evenharmonics_tmp/lib64/libevenharmonics.so
fi

chmod 0755 /dev/evenharmonics_tmp/lib/libevenharmonics.so /dev/evenharmonics_tmp/lib64/libevenharmonics.so
chcon u:object_r:vendor_file:s0 /dev/evenharmonics_tmp/lib/libevenharmonics.so /dev/evenharmonics_tmp/lib64/libevenharmonics.so

su --mount-master -c "mount -o bind /dev/evenharmonics_tmp/lib/libevenharmonics.so /vendor/lib/soundfx/libevenharmonics.so"
su --mount-master -c "mount -o bind /dev/evenharmonics_tmp/lib64/libevenharmonics.so /vendor/lib64/soundfx/libevenharmonics.so"

killall android.hardware.audio@2.0-service audioserver 2>/dev/null
sleep 4

{
  echo "=== EvenHarmonics Library Check ==="
  dumpsys media.audio_flinger | grep -B3 -A12 -i "even_harmonics"
  echo "=== Volume Listener Check (Should be empty) ==="
  dumpsys media.audio_flinger | grep -iE "volume_listener|music_helper"
  echo "=== Failed Effects Check ==="
  dumpsys media.audio_flinger | grep -B2 -A6 "NOT loaded"
} > /sdcard/evenharmonics_check.log
