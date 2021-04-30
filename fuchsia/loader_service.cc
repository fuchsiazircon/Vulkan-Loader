
#include "loader_service.h"

#include <fcntl.h>
#include <fuchsia/vulkan/loader/llcpp/fidl.h>
#include <fuchsia/io/llcpp/fidl.h>
#include <lib/fidl/llcpp/connect_service.h>
#include <lib/service/llcpp/service.h>
#include <lib/fdio/io.h>
#include <lib/fdio/directory.h>
#include <stdio.h>
#include <string.h>
#include <threads.h>
#include <zircon/syscalls.h>

static fidl::WireSyncClient<fuchsia_vulkan_loader::Loader> vulkan_loader_svc;

static zx_handle_t device_fs = ZX_HANDLE_INVALID;
void connect_to_vulkan_loader_svc(void) {
    auto svc = service::OpenServiceRoot();
    auto client_end = service::ConnectAt<fuchsia_vulkan_loader::Loader>(*svc);
    auto client = fidl::BindSyncClient(std::move(*client_end));
    zx::channel device_fs_server, device_fs_client;
    zx::channel::create(0, &device_fs_server, &device_fs_client);
    
    client.ConnectToDeviceFs(std::move(device_fs_server));

    vulkan_loader_svc = std::move(client);
    device_fs = device_fs_client.release();
}

static once_flag svc_connect_once_flag = ONCE_FLAG_INIT;

fidl::WireSyncClient<fuchsia_vulkan_loader::Loader>& get_vulkan_loader_service() {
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
