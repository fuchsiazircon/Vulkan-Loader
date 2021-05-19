/*
 *
 * Copyright (c) 2021 Google Inc.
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

#include "loader_service.h"

#include <fcntl.h>
#include <fuchsia/io/llcpp/fidl.h>
#include <fuchsia/vulkan/loader/llcpp/fidl.h>
#include <lib/fdio/directory.h>
#include <lib/fdio/io.h>
#include <lib/fidl/llcpp/connect_service.h>
#include <lib/service/llcpp/service.h>
#include <stdio.h>
#include <string.h>
#include <threads.h>
#include <zircon/status.h>
#include <zircon/syscalls.h>

#include "loader.h"

static fidl::WireSyncClient<fuchsia_vulkan_loader::Loader> vulkan_loader_svc;

static zx_handle_t device_fs = ZX_HANDLE_INVALID;

void connect_to_vulkan_loader_svc() {
    auto svc = service::OpenServiceRoot();
    auto client_end = service::ConnectAt<fuchsia_vulkan_loader::Loader>(*svc);
    if (!client_end.is_ok()) {
        loader_log(nullptr, VK_DEBUG_REPORT_ERROR_BIT_EXT, 0,
                   "connect_to_vulkan_loader_svc: Failed to connect to loader service: %s", client_end.status_string());
        return;
    }
    auto client = fidl::BindSyncClient(std::move(*client_end));
    // Disable until we're certain all existing loader versions have ConnectToDeviceFs enabled.
    // TODO(fxbug.dev/77112): Re-enable.
#if defined(ENABLE_DEVICE_FS)
    zx::channel device_fs_server, device_fs_client;
    zx_status_t status = zx::channel::create(0, &device_fs_server, &device_fs_client);
    if (status != ZX_OK) {
        loader_log(nullptr, VK_DEBUG_REPORT_ERROR_BIT_EXT, 0, "connect_to_vulkan_loader_svc: Failed to create channel: %s",
                   zx_status_get_string(status));
        return;
    }

    auto result = client.ConnectToDeviceFs(std::move(device_fs_server));
    if (!result.ok()) {
        loader_log(nullptr, VK_DEBUG_REPORT_ERROR_BIT_EXT, 0, "connect_to_vulkan_loader_svc: Failed to connect to device fs: %s",
                   result.status_string());
        return;
    }
#endif

    vulkan_loader_svc = std::move(client);
    // TODO(fxbug.dev/77112): Re-enable.
#if defined(ENABLE_DEVICE_FS)
    device_fs = device_fs_client.release();
#endif
}

static once_flag svc_connect_once_flag = ONCE_FLAG_INIT;

fidl::WireSyncClient<fuchsia_vulkan_loader::Loader>& get_vulkan_loader_service() {
    call_once(&svc_connect_once_flag, connect_to_vulkan_loader_svc);

    return vulkan_loader_svc;
}

zx_handle_t get_device_fs() {
    call_once(&svc_connect_once_flag, connect_to_vulkan_loader_svc);

    return device_fs;
}
