/* AConfiguration: the values of a typical portrait phone. */
#define _DARWIN_C_SOURCE
#include "../shim.h"

#include <stdlib.h>
#include <string.h>

struct AConfiguration {
    int mcc, mnc, orientation, touchscreen, density, keyboard, navigation, keys_hidden, nav_hidden, sdk,
        screen_size, screen_long, ui_mode_type, ui_mode_night;
    char language[2], country[2];
};

static struct AConfiguration *shim_config_new(void)
{
    struct AConfiguration *c = calloc(1, sizeof *c);
    if (c)
        *c = (struct AConfiguration){.orientation = 1 /* PORT */, .touchscreen = 3 /* FINGER */, .density = 480,
                                     .keyboard = 1 /* NOKEYS */, .navigation = 1 /* NONAV */,
                                     .keys_hidden = 1 /* NO */, .nav_hidden = 1 /* NO */, .sdk = 35,
                                     .screen_size = 2 /* NORMAL */, .screen_long = 1 /* NO */,
                                     .ui_mode_type = 1 /* NORMAL */, .ui_mode_night = 1 /* NO */,
                                     .language = {'e', 'n'}, .country = {'U', 'S'}};
    return c;
}

static void shim_config_delete(struct AConfiguration *c)
{
    free(c);
}

static void shim_config_from_asset_manager(struct AConfiguration *c, void *mgr)
{
    (void)c;
    (void)mgr; /* no resource tables: keep the defaults */
}

static void shim_config_get_language(struct AConfiguration *c, char *out)
{
    memcpy(out, c->language, 2);
}

static void shim_config_get_country(struct AConfiguration *c, char *out)
{
    memcpy(out, c->country, 2);
}

#define CONFIG_GETTER(fn, field) \
    static int fn(struct AConfiguration *c) { return c->field; }
CONFIG_GETTER(shim_config_mcc, mcc)
CONFIG_GETTER(shim_config_mnc, mnc)
CONFIG_GETTER(shim_config_orientation, orientation)
CONFIG_GETTER(shim_config_touchscreen, touchscreen)
CONFIG_GETTER(shim_config_density, density)
CONFIG_GETTER(shim_config_keyboard, keyboard)
CONFIG_GETTER(shim_config_navigation, navigation)
CONFIG_GETTER(shim_config_keys_hidden, keys_hidden)
CONFIG_GETTER(shim_config_nav_hidden, nav_hidden)
CONFIG_GETTER(shim_config_sdk, sdk)
CONFIG_GETTER(shim_config_screen_size, screen_size)
CONFIG_GETTER(shim_config_screen_long, screen_long)
CONFIG_GETTER(shim_config_ui_mode_type, ui_mode_type)
CONFIG_GETTER(shim_config_ui_mode_night, ui_mode_night)

#define E HR_SHIM
const struct hr_shim_entry hr_shim_configuration[] = {
    E("AConfiguration_new", shim_config_new),
    E("AConfiguration_delete", shim_config_delete),
    E("AConfiguration_fromAssetManager", shim_config_from_asset_manager),
    E("AConfiguration_getLanguage", shim_config_get_language),
    E("AConfiguration_getCountry", shim_config_get_country),
    E("AConfiguration_getMcc", shim_config_mcc),
    E("AConfiguration_getMnc", shim_config_mnc),
    E("AConfiguration_getOrientation", shim_config_orientation),
    E("AConfiguration_getTouchscreen", shim_config_touchscreen),
    E("AConfiguration_getDensity", shim_config_density),
    E("AConfiguration_getKeyboard", shim_config_keyboard),
    E("AConfiguration_getNavigation", shim_config_navigation),
    E("AConfiguration_getKeysHidden", shim_config_keys_hidden),
    E("AConfiguration_getNavHidden", shim_config_nav_hidden),
    E("AConfiguration_getSdkVersion", shim_config_sdk),
    E("AConfiguration_getScreenSize", shim_config_screen_size),
    E("AConfiguration_getScreenLong", shim_config_screen_long),
    E("AConfiguration_getUiModeType", shim_config_ui_mode_type),
    E("AConfiguration_getUiModeNight", shim_config_ui_mode_night),
};
#undef E
const size_t hr_shim_configuration_count = sizeof hr_shim_configuration / sizeof hr_shim_configuration[0];
