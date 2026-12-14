//
// Created by TanHao on 2025/12/24.
//

#include "render_pass_base.h"
namespace Coconut {
    void Coconut::RenderPassBase::setCommonInfo(Coconut::RenderPassCommonInfo pass_common_info) {
        m_rhi=pass_common_info.rhi;
        m_render_resource=pass_common_info.render_resource;
    }
}