#ifndef NFLOW_REDACT_H
#define NFLOW_REDACT_H

#include <stddef.h>

/* Redacts obvious PII and secrets (emails, sk- keys, Bearer tokens, long card/phone numbers) in-place. */
void nflow_redact_pii(const char *src, char *dst, size_t dst_cap);

#endif /* NFLOW_REDACT_H */
