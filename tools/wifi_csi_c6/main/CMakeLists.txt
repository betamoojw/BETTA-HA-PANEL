# SPDX-License-Identifier: LicenseRef-FNCL-1.1
idf_component_register(SRCS "main.c" PRIV_INCLUDE_DIRS "../../../main/net"
                       PRIV_REQUIRES esp_hosted esp_wifi esp_event esp_timer nvs_flash)
