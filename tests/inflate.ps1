# Compile the same inflate implementation as the ESP-IDF build.
$zdir='managed_components/espressif__zlib/zlib'
$inflate=@("-I$zdir","$zdir/inflate.c","$zdir/inftrees.c","$zdir/inffast.c",
           "$zdir/zutil.c","$zdir/adler32.c","$zdir/crc32.c")
