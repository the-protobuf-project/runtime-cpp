/* The codes of NimBLE as the port reads them; see layout.h. The bytes and the arithmetic are the Bluetooth driver's (link/drivers/bluetooth/layout.c). */
#include "link/platforms/stacks/bluetooth/nimble/layout.h"

#include "tpp/link/codes.h"

int32_t tpp_nimble_notified(int rc) {
    static const int32_t busy[] = {TPP_NIMBLE_E_EAGAIN, TPP_NIMBLE_E_ENOMEM, TPP_NIMBLE_E_EBUSY, TPP_NIMBLE_E_ENOMEM_EVT, TPP_NIMBLE_E_ESTALLED};
    return tpp_bt_notified(rc, busy, (uint32_t)(sizeof busy / sizeof busy[0]));
}

int32_t tpp_nimble_terminated(int rc) {
    if (rc == 0 || rc == TPP_NIMBLE_E_EALREADY) {
        return TPP_LINK_OK;
    }
    return rc == TPP_NIMBLE_E_ENOTCONN ? TPP_LINK_E_BAD_STATE : TPP_LINK_E_IO;
}
