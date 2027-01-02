# SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
# SPDX-License-Identifier: Apache-2.0

# clang needs the target to preprocess; a tc32 gcc has no such option
if(TOOLCHAIN_VARIANT_COMPILER STREQUAL "llvm")
  list(APPEND DTS_EXTRA_CPPFLAGS --target=tc32-unknown-none-elf)
endif()
