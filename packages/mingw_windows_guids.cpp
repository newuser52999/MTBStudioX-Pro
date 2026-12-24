// MinGW declares these SDK identifiers but its import libraries omit them.
#include <windows.h>
#include <wtypes.h>
#include <initguid.h>
#include <propkeydef.h>
#include <functiondiscoverykeys_devpkey.h>

// SPDFID_WaveFormatEx from Windows SDK 10.0.26100 SAPI.Lib.
DEFINE_GUID(SPDFID_WaveFormatEx,0xc31adbae,0x527f,0x4ff5,0xa2,0x30,0xf6,0x2b,0xb6,0x1f,0xf7,0x0c);
