#include "hyperapps/ui.h"

#include <assert.h>
#include <stddef.h>

int main(void)
{
    const ha_ui_api_v1_t *api = NULL;
    ha_ui_extension_info_t info = {0};

    info.struct_size = (uint32_t)sizeof(info);
    assert(HA_UI_ABI_VERSION_1 == 1u);
    assert(HA_UI_ABI_V1_SYMBOL[0] == 'h');
    assert(sizeof(ha_ui_handle_t) == sizeof(uint64_t));
    assert(offsetof(ha_ui_api_v1_t, abi_version) == sizeof(uint32_t));
    assert(info.struct_size == sizeof(ha_ui_extension_info_t));
    assert(api == NULL);
    return 0;
}
