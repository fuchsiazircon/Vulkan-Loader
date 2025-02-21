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

#include <algorithm>
#include <optional>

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

// Transforms `path` to be relative to DeviceFs if `path` is a sub-path of /loader-gpu-devices.
// Returns std::nullopt otherwise.
std::optional<std::string_view> MakePathRelativeToDeviceFs(std::string_view path) {
    constexpr std::string_view kDeviceFsPrefix = "/loader-gpu-devices";
    if (!path.starts_with(kDeviceFsPrefix)) {
        return std::nullopt;
    }
    path = path.substr(kDeviceFsPrefix.length());
    if (path.empty()) {
        return ".";
    }
    if (!path.starts_with('/')) {
        return std::nullopt;
    }
    return path;
}

// If the path points to a directory (e.g. it ends with a slash), or is a class path that contains
// less than three components, we want to open it as a directory rather than a service. This means
// we'll open any of the following as directories:
//
//  - .
//  - /class
//  - /class/
//  - /class/gpu
//  - /class/gpu/
//
// Paths not under the /class directory, or with more components, e.g. "/class/gpu/001", will be
// connected to as a service instead of opened as a directory.
bool DeviceFsPathIsDirectory(std::string_view path) {
    if (path == "." || path.ends_with('/')) {
        return true;
    }
    constexpr std::string_view kClassPathPrefix = "/class";
    return path.starts_with(kClassPathPrefix) && std::ranges::count(path, '/') < 3;
}

// Opens `path` under the DeviceFs handle, if any. `path` is assumed to be relative to DeviceFs.
zx_status_t OpenInDeviceFs(std::string_view path, zx_handle_t handle) {
    const zx_handle_t device_fs = get_device_fs();
    if (device_fs == ZX_HANDLE_INVALID) {
        loader_log(nullptr, VK_DEBUG_REPORT_WARNING_BIT_EXT, 0,
                   "Unable to access /loader-gpu-devices: get_device_fs() returned invalid handle.");
        return ZX_ERR_BAD_HANDLE;
    }
    if (DeviceFsPathIsDirectory(path)) {
        // If we might open a directory, ensure we use the correct permissions. Some callers
        // enumerate all GPU devices before connecting to them, which requires PERM_READABLE.
        return fdio_open3_at(device_fs, path.data(), uint64_t{fuchsia_io::wire::kPermReadable}, handle);
    }
    // Otherwise use fdio_service_connect_at to connect to the underlying device protocol.
    return fdio_service_connect_at(device_fs, path.data(), handle);
}

VKAPI_ATTR VkResult VKAPI_CALL loader_fdio_open_in_namespace(const char* const pName, uint32_t handle) {
    zx_status_t status;
    std::optional relative_to_device_fs = MakePathRelativeToDeviceFs(pName);
    if (relative_to_device_fs) {
        // Accesses to subpaths of /loader-gpu-devices should be redirected through the DeviceFs
        // exposed by the loader service. See README.md in this directory for details.
        status = OpenInDeviceFs(*relative_to_device_fs, handle);
    } else {
        // Assume all other paths are attempts to connect to services under our namespace.
        status = fdio_service_connect(pName, handle);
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
