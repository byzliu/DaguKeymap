[ "$(getprop ro.product.device)" = "dagu" ] || abort "! This module requires Xiaomi dagu"
[ "$(getprop ro.build.version.sdk)" = "34" ] || abort "! This build requires Android 14"
[ "$(getprop ro.build.version.incremental)" = "OS2.0.10.0.ULZCNXM" ] || abort "! This build supports OS2.0.10.0.ULZCNXM"
# Magisk's overlay directory can be older than Android's cached parse of the previous APK.
# Invalidate this application's generated parse entry before PackageManager's next boot scan.
for cache in /data/system/package_cache/*/DaguKeymap-16-*; do
    [ -f "$cache" ] && rm -f "$cache"
done
ui_print "- Mounting the LSPosed APK as a system application on next boot"
