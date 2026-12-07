# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
# Route the committed NVS preference to a fresh service process.
execute_process(COMMAND "${SERVICE}" --status-switch COMMAND "${SERVICE}" --status-boot
                RESULTS_VARIABLE exits TIMEOUT 15)
if(NOT "${exits}" STREQUAL "0;0")
  message(FATAL_ERROR "Status card switch / persisted restart failed: ${exits}")
endif()
execute_process(COMMAND "${SERVICE}" --status-invalid RESULT_VARIABLE invalid TIMEOUT 15)
if(NOT "${invalid}" STREQUAL "0")
  message(FATAL_ERROR "Invalid saved KNX configuration check failed: ${invalid}")
endif()
