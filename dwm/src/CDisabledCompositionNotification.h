#pragma once

// docs/CDisabledCompositionNotification.md: the balloon when an application or a mirror driver disables composition. Icon 9905.

#include "CSystrayNotification.h"

class CDisabledCompositionNotification : public CSystrayNotification
{
public:
    void Show();
    void Remove();
    bool OwnsIconId(UINT uId) override;
};
