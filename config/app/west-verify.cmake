# SPDX-License-Identifier: Apache-2.0
# Zephyr's kernel project is initialized after West discovery and before its
# drivers are added; retain the actual West verifier with an isolated manifest.
set(WEST "${CMAKE_CURRENT_LIST_DIR}/vendor/west-verify" CACHE INTERNAL "West" FORCE)
