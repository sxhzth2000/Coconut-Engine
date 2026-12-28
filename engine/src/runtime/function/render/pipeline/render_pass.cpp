//
// Created by TanHao on 2026/1/12.
//

#include "render_pass.h"

#include "runtime/core/base/macro.h"

namespace Coconut {
    void RenderPass::init(const RenderPassInitInfo* init_info) {
        LOG_INFO("");
        LOG_INFO(":set global resource");
        m_global_render_resource =
        &(std::static_pointer_cast<RenderResource>(m_render_resource)->m_global_render_resource);

        if (!m_global_render_resource) {
            LOG_ERROR("Global render resource is null!");
            return;
        }

    }
}
