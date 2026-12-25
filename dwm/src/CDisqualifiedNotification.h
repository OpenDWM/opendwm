#pragma once

// docs/CDisqualifiedNotification.md: the balloon when the assessment turns composition or transparency off. Icon 9906.

#include "CSystrayNotification.h"

class CDisqualifiedNotification : public CSystrayNotification
{
public:
    void Show(bool fTransparency);
    void Remove();
    bool OwnsIconId(UINT uId) override;
};
