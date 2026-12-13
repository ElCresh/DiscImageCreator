/* GetThreadId for Windows 2000 and XP.
 *
 * libgcc's gthr-win32.o (GCC 13, win32 thread model), which libstdc++ pulls
 * in for its exception-handling mutexes, imports GetThreadId from
 * kernel32.dll. That function exists only from Windows Vista (Server 2003 SP1),
 * so without this file the .exe does not start on 2000 or XP ("entry point
 * not found"). Defining the import pointer here makes the linker take this
 * one instead of the kernel32 import: same result, through
 * NtQueryInformationThread (ntdll.dll, present on Windows 2000), looked up
 * at run time.
 */
#include <windows.h>

typedef struct {
	LONG ExitStatus;
	PVOID TebBaseAddress;
	HANDLE UniqueProcess;
	HANDLE UniqueThread;
	ULONG_PTR AffinityMask;
	LONG Priority;
	LONG BasePriority;
} W2K_THREAD_BASIC_INFORMATION;

typedef LONG (WINAPI *NtQueryInformationThread_t)(HANDLE, int, PVOID, ULONG, PULONG);

static DWORD WINAPI w2k_GetThreadId(HANDLE thread)
{
	static NtQueryInformationThread_t query;
	W2K_THREAD_BASIC_INFORMATION info;
	if (thread == GetCurrentThread()) {
		return GetCurrentThreadId();
	}
	if (!query) {
		HMODULE ntdll = GetModuleHandleA("ntdll.dll");
		query = ntdll ? (NtQueryInformationThread_t)(void (*)(void))
			GetProcAddress(ntdll, "NtQueryInformationThread") : NULL;
		if (!query) {
			SetLastError(ERROR_PROC_NOT_FOUND);
			return 0;
		}
	}
	/* 0 = ThreadBasicInformation */
	if (query(thread, 0, &info, sizeof(info), NULL) < 0) {
		SetLastError(ERROR_INVALID_HANDLE);
		return 0;
	}
	return (DWORD)(ULONG_PTR)info.UniqueThread;
}

/* the import pointer libgcc calls through (__imp__GetThreadId@4) */
DWORD (WINAPI *w2k_imp_GetThreadId)(HANDLE) __asm__("__imp__GetThreadId@4")
	= w2k_GetThreadId;
