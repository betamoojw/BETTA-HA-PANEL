/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#pragma once
/* Only the S3 clock fixture supplies a synthetic station. */
#ifdef WIFI_CSI_TEST
#define SOC_WIFI_SUPPORTED 1
#else
#define SOC_WIFI_SUPPORTED 0
#endif
