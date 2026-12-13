/* MinGW-w64 ntddcdrm.h is older than the WDK 7600 one the official build
   uses (no CD_RAW_READ_SUBCODE_SIZE, no DiscSubType in the ATIP block).
   DiscImageCreator carries a copy of the WDK header for its Linux build:
   use that one, with the NTDDI_VERSION of the official build (Windows 7
   SDK), so its NTDDI_VERSION branches pick the same structures (for
   example the INQUIRYDATA of scsi.h). _WIN32_WINNT stays 0x0500 for
   everything else. */
#pragma push_macro("NTDDI_VERSION")
#undef NTDDI_VERSION
#define NTDDI_VERSION NTDDI_WIN7
#include "../../DiscImageCreator/_linux/ntddcdrm.h"
#pragma pop_macro("NTDDI_VERSION")
