#include "plugin.h"

#include <clap/clap.h>

#include <cstring>
#include <new>

namespace {

std::uint32_t CLAP_ABI factory_count(const clap_plugin_factory*) {
    return 1;
}

const clap_plugin_descriptor* CLAP_ABI factory_descriptor(const clap_plugin_factory*, std::uint32_t index) {
    return index == 0 ? bandido::Plugin::descriptor() : nullptr;
}

const clap_plugin* CLAP_ABI factory_create(const clap_plugin_factory*, const clap_host* host,
    const char* plugin_id) {
    if (host == nullptr || plugin_id == nullptr ||
        std::strcmp(plugin_id, bandido::Plugin::descriptor()->id) != 0)
        return nullptr;
    auto* plugin = new (std::nothrow) bandido::Plugin(host);
    return plugin != nullptr ? plugin->plugin_interface() : nullptr;
}

const clap_plugin_factory factory = {
    &factory_count,
    &factory_descriptor,
    &factory_create
};

bool CLAP_ABI entry_init(const char*) {
    return true;
}

void CLAP_ABI entry_deinit() {
}

const void* CLAP_ABI entry_get_factory(const char* factory_id) {
    if (factory_id != nullptr && std::strcmp(factory_id, CLAP_PLUGIN_FACTORY_ID) == 0)
        return &factory;
    return nullptr;
}

}

extern "C" CLAP_EXPORT const clap_plugin_entry clap_entry = {
    CLAP_VERSION_INIT,
    &entry_init,
    &entry_deinit,
    &entry_get_factory
};
