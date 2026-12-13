// Calls xml.cpp's ReadWriteDat as `fd` and `disk` would after a read, on an
// image file that already exists, so that the .dat of DiscImageCreator can
// be made without a drive. Linked twice by Makefile.mingw (`make test`): with
// w2k/xmllite_shim.cpp and with the real xmllite.dll; the two .dat files
// must be identical.
//
//   dat_test IMAGE.bin [/d]     writes IMAGE.dat (and IMAGE_suppl.dat)
//
// Built with the flags of DiscImageCreator (stdafx.h forced in).
#include "struct.h"
#include "xml.h"
#include "_external/crc32.h"

// defined in DiscImageCreator.cpp, which has main() and is not linked here
BYTE g_aSyncHeader[SYNC_SIZE] = {
	0x00, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0x00
};

int stopMessage(void)
{
	return TRUE;
}

int main(int argc, char* argv[])
{
	if (argc < 2) {
		fprintf(stderr, "usage: dat_test IMAGE.bin [/d]\n");
		return 2;
	}
	CoInitialize(NULL);
	make_crc_table(); // as exec() does before reading
	_TCHAR szFullPath[_MAX_PATH] = {};
	if (!GetFullPathName(argv[1], _MAX_PATH, szFullPath, NULL)) {
		return 1;
	}
	// as printAndSetPath does for ReadWriteDat's szDir
	_TCHAR szDrive[_MAX_DRIVE] = {}, szDir[_MAX_DIR] = {};
	_TCHAR szFname[_MAX_FNAME] = {}, szExt[_MAX_EXT] = {};
	_tsplitpath(szFullPath, szDrive, szDir, szFname, szExt);

	EXEC_TYPE execType = fd;
	EXT_ARG extArg = {};
	if (argc > 2 && !strcmp(argv[2], "/d")) {
		extArg.byDatExpand = TRUE;
	}
	DEVICE device = {};
	DISC disc = {};
	disc.dwBytesPerSector = 512;
	HASH hash = {};
	hash.uiMax = 0;
	hash.pHashChunk = (PHASH_CHUNK)calloc(1, sizeof(HASH_CHUNK));
	BOOL ok = ReadWriteDat(&execType, &extArg, &device, &disc, szFullPath, szDir,
		SUB_DESYNC_TYPE::NoDesync, &hash);
	free(hash.pHashChunk);
	return ok ? 0 : 1;
}
