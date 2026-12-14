#ifndef KK_WEATHER_CODE_H
#define KK_WEATHER_CODE_H

#ifdef __cplusplus
extern "C" {
#endif

/* WMO weather code -> 0 clear, 1 partly, 2 cloudy, 3 fog, 4 drizzle,
 * 5 rain, 6 snow, 7 thunder. Pure function, host-testable. */
int kk_weather_condition(int code);

#ifdef __cplusplus
}
#endif

#endif /* KK_WEATHER_CODE_H */
