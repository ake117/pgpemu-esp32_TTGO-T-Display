#ifndef __PGP_BUTTONS_H__
#define __PGP_BUTTONS_H__

typedef void (*pgp_manual_push_cb_t)(void);

void pgp_buttons_init(pgp_manual_push_cb_t manual_push_cb);

#endif /* __PGP_BUTTONS_H__ */
