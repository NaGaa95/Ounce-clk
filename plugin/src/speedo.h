#pragma once

#include <ounceclk.h>

// Only some system programs may read the fuses. toolbox.json takes the rights of one until the values are saved.
namespace Speedo
{
    bool HasRights();
    bool Read(OunceClkSpeedo* out);
    bool GiveUpRights();
}
