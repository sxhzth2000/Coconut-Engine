//
// Created by TanHao on 2025/12/24.
//

#pragma once
#include <memory>
#include "runtime/function/render/resource/render_resource.h"




    namespace Coconut {
        class RHI;
        class RenderResourceBase;
        struct RenderPassInitInfo
        {};
        struct RenderPassCommonInfo
        {
            std::shared_ptr<RHI>                rhi;
            std::shared_ptr<RenderResourceBase> render_resource;
        };

        class RenderPassBase {
        public:
            virtual ~RenderPassBase() = default;

            //
            virtual void init(const RenderPassInitInfo* init_info) =0 ;
            virtual void setCommonInfo(RenderPassCommonInfo pass_common_info);



        protected:
            std::shared_ptr<RHI> m_rhi;
            std::shared_ptr<RenderResourceBase> m_render_resource;
        };
    }
