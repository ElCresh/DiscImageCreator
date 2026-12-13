// XmlLite for the Windows 2000 build of DiscImageCreator.
//
// xmllite.dll does not exist on Windows 2000, and MinGW has no ATL. xml.cpp
// keeps its Windows code unchanged: the interfaces are MinGW's <xmllite.h>,
// CreateXmlWriter and CreateXmlReader are implemented in xmllite_shim.cpp
// (only what xml.cpp uses, with the same output bytes as XmlLite), and
// CComPtr is the minimal smart pointer below.
#pragma once
#include <ole2.h>
#include <xmllite.h>

// The part of ATL's CComPtr that xml.cpp uses: construction from NULL or a
// pointer, copies (functions take it by value), ->, & and conversion.
template <class T>
class CComPtr {
public:
	T* p;
	CComPtr() : p(NULL) {}
	CComPtr(T* lp) : p(lp) { if (p) p->AddRef(); }
	CComPtr(const CComPtr<T>& other) : p(other.p) { if (p) p->AddRef(); }
	~CComPtr() { if (p) p->Release(); }
	CComPtr<T>& operator=(T* lp) {
		if (lp) lp->AddRef();
		if (p) p->Release();
		p = lp;
		return *this;
	}
	CComPtr<T>& operator=(const CComPtr<T>& other) { return *this = other.p; }
	operator T*() const { return p; }
	T* operator->() const { return p; }
	// as ATL: only on an empty pointer, to receive a new one
	T** operator&() { return &p; }
};
