#include "kk_weather_code.h"

int kk_weather_condition(int code)
{
    if (code == 0) {
        return 0;
    }
    if (code >= 1 && code <= 2) {
        return 1;
    }
    if (code == 3) {
        return 2;
    }
    if (code == 45 || code == 48) {
        return 3;
    }
    if (code >= 51 && code <= 57) {
        return 4;
    }
    if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) {
        return 5;
    }
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) {
        return 6;
    }
    if (code >= 95) {
        return 7;
    }
    return 2;
}
