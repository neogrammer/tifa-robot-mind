// The Windows macros, made by hand, for the macro rule (tests/windows_macros.cpp).
// windows.h defines all of these as macros, so none of them can be the name of
// anything in Tifa: a field, a parameter, a local, a function. Most are plain
// words (near, far, small, interface, IN, OUT, ERROR, DELETE, ...), which is
// how iteration 10 shipped a View with a field called near, broken in every
// file that includes windows.h.
//
// No include guard, on purpose: OpenCV's headers undefine small, min and max
// in self-defence, so this list is included again after them.
#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif
#ifndef near
#define near
#endif
#ifndef far
#define far
#endif
#ifndef NEAR
#define NEAR near
#endif
#ifndef FAR
#define FAR far
#endif
#ifndef pascal
#define pascal
#endif
#ifndef cdecl
#define cdecl
#endif
#ifndef CONST
#define CONST const
#endif
#ifndef VOID
#define VOID void
#endif
#ifndef IN
#define IN
#endif
#ifndef OUT
#define OUT
#endif
#ifndef OPTIONAL
#define OPTIONAL
#endif
#ifndef small
#define small char
#endif
#ifndef hyper
#define hyper long long
#endif
#ifndef interface
#define interface struct
#endif
#ifndef PURE
#define PURE = 0
#endif
#ifndef THIS
#define THIS void
#endif
#ifndef THIS_
#define THIS_
#endif
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#ifndef ERROR
#define ERROR 0
#endif
#ifndef DELETE
#define DELETE (0x00010000L)
#endif
#ifndef IGNORE
#define IGNORE 0
#endif
#ifndef INFINITE
#define INFINITE 0xFFFFFFFF
#endif
#ifndef TRANSPARENT
#define TRANSPARENT 1
#endif
#ifndef OPAQUE
#define OPAQUE 2
#endif
#ifndef ABSOLUTE
#define ABSOLUTE 1
#endif
#ifndef RELATIVE
#define RELATIVE 2
#endif
#ifndef DIFFERENCE
#define DIFFERENCE 11
#endif
#ifndef MAX_PATH
#define MAX_PATH 260
#endif
#ifndef RGB
#define RGB(r, g, b) ((((r) & 0xff) << 16) | (((g) & 0xff) << 8) | ((b) & 0xff))
#endif
#ifndef TEXT
#define TEXT(quote) quote
#endif
#ifndef LOWORD
#define LOWORD(l) ((l) & 0xffff)
#endif
#ifndef HIWORD
#define HIWORD(l) (((l) >> 16) & 0xffff)
#endif
#ifndef LOBYTE
#define LOBYTE(w) ((w) & 0xff)
#endif
#ifndef HIBYTE
#define HIBYTE(w) (((w) >> 8) & 0xff)
#endif
#ifndef MAKEWORD
#define MAKEWORD(a, b) (((a) & 0xff) | (((b) & 0xff) << 8))
#endif
#ifndef MAKELONG
#define MAKELONG(a, b) (((a) & 0xffff) | (((b) & 0xffff) << 16))
#endif
#ifndef Yield
#define Yield()
#endif
#ifndef GetCurrentTime
#define GetCurrentTime() GetTickCount()
#endif
#ifndef ZeroMemory
#define ZeroMemory(p, n) memset((p), 0, (n))
#endif
#ifndef CopyMemory
#define CopyMemory(d, s, n) memcpy((d), (s), (n))
#endif
#ifndef FillMemory
#define FillMemory(p, n, v) memset((p), (v), (n))
#endif
#ifndef MoveMemory
#define MoveMemory(d, s, n) memmove((d), (s), (n))
#endif
#ifndef GetObject
#define GetObject GetObjectA
#endif
#ifndef SendMessage
#define SendMessage SendMessageA
#endif
#ifndef GetMessage
#define GetMessage GetMessageA
#endif
#ifndef CreateFile
#define CreateFile CreateFileA
#endif
#ifndef DeleteFile
#define DeleteFile DeleteFileA
#endif
#ifndef CopyFile
#define CopyFile CopyFileA
#endif
#ifndef MoveFile
#define MoveFile MoveFileA
#endif
#ifndef CreateDirectory
#define CreateDirectory CreateDirectoryA
#endif
#ifndef RemoveDirectory
#define RemoveDirectory RemoveDirectoryA
#endif
#ifndef GetCurrentDirectory
#define GetCurrentDirectory GetCurrentDirectoryA
#endif
#ifndef SearchPath
#define SearchPath SearchPathA
#endif
#ifndef GetTempPath
#define GetTempPath GetTempPathA
#endif
#ifndef GetProp
#define GetProp GetPropA
#endif
#ifndef SetProp
#define SetProp SetPropA
#endif
#ifndef RemoveProp
#define RemoveProp RemovePropA
#endif
#ifndef LoadImage
#define LoadImage LoadImageA
#endif
#ifndef LoadString
#define LoadString LoadStringA
#endif
#ifndef DrawText
#define DrawText DrawTextA
#endif
#ifndef PlaySound
#define PlaySound PlaySoundA
#endif
#ifndef FormatMessage
#define FormatMessage FormatMessageA
#endif
#ifndef CreateEvent
#define CreateEvent CreateEventA
#endif
#ifndef CreateMutex
#define CreateMutex CreateMutexA
#endif
#ifndef GetClassName
#define GetClassName GetClassNameA
#endif
#ifndef GetUserName
#define GetUserName GetUserNameA
#endif
#ifndef GetComputerName
#define GetComputerName GetComputerNameA
#endif
#ifndef FindText
#define FindText FindTextA
#endif
