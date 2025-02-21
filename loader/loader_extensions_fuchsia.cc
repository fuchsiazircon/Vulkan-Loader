/*
 *
 * Copyright (c) 2018 Google Inc.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 */

#include <fidl/fuchsia.io/cpp/wire.h>
#include <lib/fdio/directory.h>
#include <lib/stdcompat/string_view.h>
#include <limits.h>

// Include this file as it ensures that `__Fuchsia_API_level__`, which is used below, is correctly
// defined.
#include <zircon/availability.h>

#include "loader.h"
#include "loader_fuchsia_service.h"
#include "log.h"

namespace {

using PFN_vkOpenInNamespaceAddr = VkResult(VKAPI_PTR*)(const char*, uint32_t);
using PFN_vkInitializeOpenInNamespaceCallbackAddr = void(VKAPI_PTR*)(PFN_vkOpenInNamespaceAddr);

using PFN_vkSetFuchsiaApiLevel = void(VKAPI_PTR*)(uint32_t);

VKAPI_ATTR VkResult VKAPI_CALL loader_fdio_open_in_namespace(const char* const pName, uint32_t handle) {
    constexpr std::string_view kGpuDevicePrefix = "/loader-gpu-devices";
    zx_status_t status;
    if (cpp20::starts_with(std::string_view{pName}, kGpuDevicePrefix)) {
        // Accesses to subpaths of /loader-gpu-devices should be redirected through the devicefs
        // exposed by the loader service. See README.md in this directory for details.
        zx_handle_t device_fs = get_device_fs();
        if (!device_fs) {
            return VK_ERROR_INITIALIZATION_FAILED;
        }
        const char* new_name = pName + kGpuDevicePrefix.length();
        if (std::string_view{new_name}.empty()) {
            new_name = ".";
        } else {
            if (new_name[0] != '/') {
                // Name must be "/loader-gpu-devices/", or that's a bug.
                return VK_ERROR_INITIALIZATION_FAILED;
            }
        }
        status = fdio_open3_at(device_fs, new_name, uint64_t{fuchsia_io::wire::kPermReadable}, handle);
    } else {
        status = fdio_open3(pName, uint64_t{fuchsia_io::wire::kPermReadable}, handle);
    }

    if (status == ZX_OK) {
        return VK_SUCCESS;
    }
    loader_log(nullptr, VK_DEBUG_REPORT_WARNING_BIT_EXT, 0, "Failed to open in namespace %s - error %d", pName, status);
    return VK_ERROR_INITIALIZATION_FAILED;
}

}  // namespace

void loader_initialize_icd_services(loader_platform_dl_handle handle) {
    PFN_vkInitializeOpenInNamespaceCallbackAddr fp_initialize_open_in_namespace_callback_addr;
    PFN_vkSetFuchsiaApiLevel fp_vk_set_fuchsia_api_level;

    fp_vk_set_fuchsia_api_level =
        reinterpret_cast<PFN_vkSetFuchsiaApiLevel>(loader_platform_get_proc_address(handle, "vk_icdSetFuchsiaApiLevel"));
    if (fp_vk_set_fuchsia_api_level) {
        fp_vk_set_fuchsia_api_level(__Fuchsia_API_level__);
    }

    fp_initialize_open_in_namespace_callback_addr = reinterpret_cast<PFN_vkInitializeOpenInNamespaceCallbackAddr>(
        loader_platform_get_proc_address(handle, "vk_icdInitializeOpenInNamespaceCallback"));
    if (fp_initialize_open_in_namespace_callback_addr) {
        fp_initialize_open_in_namespace_callback_addr(&loader_fdio_open_in_namespace);
        // ICD isn't required to expose this entrypoint.
    }
}
