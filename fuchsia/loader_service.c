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
#include <fuchsia/vulkan/loader/c/fidl.h>
#include <lib/fdio/io.h>
#include <lib/fdio/directory.h>
#include <stdio.h>
#include <string.h>
#include <threads.h>
#include <zircon/status.h>
#include <zircon/syscalls.h>

#include "loader.h"

static zx_handle_t vulkan_loader_svc = ZX_HANDLE_INVALID;

static zx_handle_t device_fs = ZX_HANDLE_INVALID;

void connect_to_vulkan_loader_svc(void) {
    zx_handle_t client, server;
    if (zx_channel_create(0, &client, &server) != ZX_OK) return;
    zx_status_t status;
    status = fdio_service_connect("/svc/" fuchsia_vulkan_loader_Loader_Name, server);
    if (status != ZX_OK) {
        loader_log(NULL, VK_DEBUG_REPORT_ERROR_BIT_EXT, 0, "connect_to_vulkan_loader_svc: Failed to connect to service: %s",
                   zx_status_get_string(status));
        zx_handle_close(client);
        return;
    }

    vulkan_loader_svc = client;

    zx_handle_t device_fs_server, device_fs_client;
    status = zx_channel_create(0, &device_fs_server, &device_fs_client);
    if (status != ZX_OK) {
        loader_log(NULL, VK_DEBUG_REPORT_ERROR_BIT_EXT, 0, "connect_to_vulkan_loader_svc: Failed to create channel: %s",
                   zx_status_get_string(status));
        return;
    }
    status = fuchsia_vulkan_loader_LoaderConnectToDeviceFs(vulkan_loader_svc, device_fs_server);
    if (status != ZX_OK) {
        loader_log(NULL, VK_DEBUG_REPORT_ERROR_BIT_EXT, 0, "connect_to_vulkan_loader_svc: Failed to connect to device FS: %s",
                   zx_status_get_string(status));
        zx_handle_close(device_fs_client);
        return;
    }
    device_fs = device_fs_client;
}

static once_flag svc_connect_once_flag = ONCE_FLAG_INIT;

zx_handle_t get_vulkan_loader_service(void) {
    call_once(&svc_connect_once_flag, connect_to_vulkan_loader_svc);

    return vulkan_loader_svc;
}

zx_handle_t get_device_fs(void) {
    call_once(&svc_connect_once_flag, connect_to_vulkan_loader_svc);

    return device_fs;
}
