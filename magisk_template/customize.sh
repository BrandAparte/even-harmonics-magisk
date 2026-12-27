#!/system/bin/sh
SKIPMOUNT=false
PROPFILE=true
POSTFSDATA=false
LATESTARTSERVICE=true

ui_print "***********************************************"
ui_print "  2nd-Order Even Harmonics DSP (32% Warmth)    "
ui_print "***********************************************"

MOD_ETC="$MODPATH/system/vendor/etc"
mkdir -p "$MOD_ETC"

# Prefer unmounted stock XML so re-flashing stays 100% clean
if [ -f "/system/vendor/etc/audio_effects.xml" ]; then
  SRC_XML="/system/vendor/etc/audio_effects.xml"
elif [ -f "/vendor/etc/audio_effects.xml" ]; then
  SRC_XML="/vendor/etc/audio_effects.xml"
else
  abort "! Could not find audio_effects.xml"
fi

cp -f "$SRC_XML" "$MOD_ETC/audio_effects.xml"

# Remove stock volume_listener / music_helper and any prior entries safely
sed -i '/volume_listener/d' "$MOD_ETC/audio_effects.xml"
sed -i '/music_helper/d' "$MOD_ETC/audio_effects.xml"
sed -i '/name="even_harmonics"/d' "$MOD_ETC/audio_effects.xml"
sed -i '/effect="even_harmonics"/d' "$MOD_ETC/audio_effects.xml"

# Register libevenharmonics.so using relative filename (required by OxygenOS EffectsFactory)
sed -i 's|<libraries>|<libraries>\n        <library name="even_harmonics" path="libevenharmonics.so"/>|' "$MOD_ETC/audio_effects.xml"
sed -i 's|<effects>|<effects>\n        <effect name="even_harmonics" library="even_harmonics" uuid="e4a7c810-9b32-11ef-8a1c-0242ac120002"/>|' "$MOD_ETC/audio_effects.xml"
sed -i 's|<stream type="music">|<stream type="music">\n            <apply effect="even_harmonics"/>|' "$MOD_ETC/audio_effects.xml"

set_perm_recursive "$MODPATH" 0 0 0755 0644
set_perm_recursive "$MODPATH/system/vendor/lib" 0 0 0755 0755 u:object_r:vendor_file:s0
set_perm_recursive "$MODPATH/system/vendor/lib64" 0 0 0755 0755 u:object_r:vendor_file:s0
set_perm "$MOD_ETC/audio_effects.xml" 0 0 0644 u:object_r:vendor_configs_file:s0
