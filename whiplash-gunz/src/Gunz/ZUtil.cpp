#include "stdafx.h"
#include "ZUtil.h"


void ShowIExplorer(BOOL bShow, const char* szTitleTok)
{
#ifndef _PUBLISH
	return;
#endif

// Stub for non-Windows platforms
    if(bShow) {
        mlog("Request to show IE explorer with title token: %s\n", szTitleTok);
    }
}
