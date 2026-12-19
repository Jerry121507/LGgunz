#include "stdafx.h"
#include "MBSliderLook.h"
#include "MBitmapDrawer.h"
#include <algorithm>
#include <cmath>

void MBSliderThumbLook::OnDraw(MSliderThumb* pThumb, MDrawContext* pDC)
{
	MRECT r = pThumb->GetInitialClientRect();
	if (m_pBitmap == NULL) {
		pDC->SetColor(MCOLOR(m_ThumbColor));
		pDC->FillRectangle(r);
	}  else {
		pDC->SetBitmap(m_pBitmap);
		// The thumb occupies the slider's full hit-test height, but its bitmap
		// has its own aspect ratio. Scale from its authored width and center the
		// visual vertically so high-DPI layouts do not stretch it into the track.
		const float scale = (float)r.w / std::max(1, m_pBitmap->GetWidth());
		const int bitmapHeight = std::max(1, (int)std::lround(m_pBitmap->GetHeight() * scale));
		pDC->Draw(r.x, r.y + (r.h - bitmapHeight) / 2, r.w, bitmapHeight);
	}
}

MBSliderThumbLook::MBSliderThumbLook(void)
{
	m_pBitmap = NULL;
	m_pPressedBitmap = NULL;
}

MSIZE MBSliderThumbLook::GetDefaultSize(MSliderThumb* pThumb)
{
	if(m_pBitmap==NULL) return MSliderThumbLook::GetDefaultSize(pThumb);
	return MSIZE(m_pBitmap->GetWidth(), m_pBitmap->GetWidth());
}
