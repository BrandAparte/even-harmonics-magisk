#!/system/bin/sh
SKIPUNZIP=0

ui_print "********************************************************"
ui_print "  EvenHarmonics 2nd-Order DSP Module v1.0               "
ui_print "********************************************************"

MIRROR=""
if [ -d "/sbin/.magisk/mirror" ]; then
  MIRROR="/sbin/.magisk/mirror"
elif [ -d "/debug_ramdisk/.magisk/mirror" ]; then
  MIRROR="/debug_ramdisk/.magisk/mirror"
fi

ui_print "- Patching clean stock audio_effects configs..."

for DIR in /vendor/etc /odm/etc /system/etc; do
  for FILE in audio_effects.xml audio_effects.conf; do
    SRC="${MIRROR}${DIR}/${FILE}"
    [ -f "$SRC" ] || SRC="${DIR}/${FILE}"

    if [ -f "$SRC" ]; then
      ui_print "  Patching: $DIR/$FILE"
      if [ "$DIR" = "/system/etc" ]; then
        TARGET_DIR="$MODPATH/system/etc"
      else
        TARGET_DIR="$MODPATH/system$DIR"
      fi

      mkdir -p "$TARGET_DIR"
      cp -af "$SRC" "$TARGET_DIR/$FILE"

      if [ "$FILE" = "audio_effects.xml" ]; then
        # Preserve volume_listener and music_helper removal
        sed -i '/volume_listener/d' "$TARGET_DIR/$FILE"
        sed -i '/libvolumelistener.so/d' "$TARGET_DIR/$FILE"
        sed -i '/music_helper/d' "$TARGET_DIR/$FILE"
        sed -i '/403ab580-4d31-11e3-8f96-0800200c9a66/d' "$TARGET_DIR/$FILE"
        sed -i '/09e8ede0-ddde-11db-b4f6-0002a5d5c51b/d' "$TARGET_DIR/$FILE"

        # Register libevenharmonics.so and attach to music stream
        if ! grep -q "libevenharmonics.so" "$TARGET_DIR/$FILE"; then
          sed -i 's|<libraries>|<libraries>\n        <library name="even_harmonics" path="libevenharmonics.so"/>|' "$TARGET_DIR/$FILE"
          sed -i 's|<effects>|<effects>\n        <effect name="even_harmonics" library="even_harmonics" uuid="e4a7c810-9b32-11ef-8a1c-0242ac120002"/>|' "$TARGET_DIR/$FILE"
          sed -i 's|<stream type="music">|<stream type="music">\n            <apply effect="even_harmonics"/>|' "$TARGET_DIR/$FILE"
        fi
      elif [ "$FILE" = "audio_effects.conf" ]; then
        sed -i '/volume_listener/,/}/d' "$TARGET_DIR/$FILE"
        sed -i '/music_helper/,/}/d' "$TARGET_DIR/$FILE"
        if ! grep -q "libevenharmonics.so" "$TARGET_DIR/$FILE"; then
          sed -i 's|^libraries {|libraries {\n  even_harmonics {\n    path /vendor/lib/soundfx/libevenharmonics.so\n  }|' "$TARGET_DIR/$FILE"
          sed -i 's|^effects {|effects {\n  even_harmonics {\n    library even_harmonics\n    uuid e4a7c810-9b32-11ef-8a1c-0242ac120002\n  }|' "$TARGET_DIR/$FILE"
        fi
      fi
    fi
  done
done

set_perm_recursive "$MODPATH" 0 0 0755 0644
set_perm "$MODPATH/service.sh" 0 0 0755
ui_print "- Installation complete! Reboot to activate."
