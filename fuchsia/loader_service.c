
#include "loader_service.h"

#include <fcntl.h>
#include <fuchsia/vulkan/loader/c/fidl.h>
#include <lib/fdio/io.h>
#include <lib/fdio/directory.h>
#include <stdio.h>
#include <string.h>
#include <threads.h>
#include <zircon/syscalls.h>

static zx_handle_t vulkan_loader_svc = ZX_HANDLE_INVALID;

static zx_handle_t device_fs = ZX_HANDLE_INVALID;
void connect_to_vulkan_loader_svc(void) {
    zx_handle_t svc1, svc2;
    if (zx_channel_create(0, &svc1, &svc2) != ZX_OK) return;

    if (fdio_service_connect("/svc/" fuchsia_vulkan_loader_Loader_Name, svc1) != ZX_OK) {
        zx_handle_close(svc2);
        return;
    }

    vulkan_loader_svc = svc2;

    zx_handle_t device_fs_server, device_fs_client;
    if (zx_channel_create(0, &device_fs_server, &device_fs_client) != ZX_OK) { return; }
    zx_status_t st = fuchsia_vulkan_loader_LoaderConnectToDeviceFs(vulkan_loader_svc, device_fs_server);
    if (st != ZX_OK) {
        zx_handle_close(device_fs_client);
        return;
    }
    device_fs = device_fs_client;
}

static once_flag svc_connect_once_flag = ONCE_FLAG_INIT;

zx_handle_t get_vulkan_loader_service() {
    // If we couldn't find the library in our own namespace, connect to the
    // loader service to request this library.
    call_once(&svc_connect_once_flag, connect_to_vulkan_loader_svc);

    return vulkan_loader_svc;

}

zx_handle_t get_device_fs() {
    // If we couldn't find the library in our own namespace, connect to the
    // loader service to request this library.
    call_once(&svc_connect_once_flag, connect_to_vulkan_loader_svc);

    return device_fs;
}
