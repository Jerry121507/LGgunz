#ifndef _MSCALABLELOOK_H
#define _MSCALABLELOOK_H

#include "Mint.h"

#define DEFAULT_BASIC_WIDTH	1600

class MScalableLook {

public:

	MScalableLook() { m_bScale = false; m_nBasicWidth = DEFAULT_BASIC_WIDTH; }

	bool		m_bScale;		// 해상도에 따라 (프레임을) 스케일한다
	int			m_nBasicWidth;	// 기준 해상도 Width

	void SetScaleEnable(bool b) {
		m_bScale = b;
	}

	void SetBasicWidth(int n) {
		m_nBasicWidth = n;
	}


	// Ratio of the current workspace to the reference resolution (m_nBasicWidth x 3/4 of it).
	// The smaller of the width and height ratios is used: the dialogs are laid out by height
	// (Mint scales by height / 600), so scaling the frame and button bitmaps by width alone makes
	// their header and borders too thick on screens wider than 4:3 (1920x953, 2560x1080, ...).
	// On a 4:3 workspace both ratios are equal, so nothing changes there.
	float GetScale() {
		if (!m_bScale) return 1.f;
		const float fWidthScale = (float)MGetWorkspaceWidth() / (float)m_nBasicWidth;
		const float fHeightScale = (float)MGetWorkspaceHeight() / ((float)m_nBasicWidth * 3.f / 4.f);
		return fWidthScale < fHeightScale ? fWidthScale : fHeightScale;
	}
};

#endif