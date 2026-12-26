// A depth surface copied by drawing.
//
// vkCmdCopyImage of depth is the copy engine's on NVIDIA's open driver, a unit
// apart from the one that draws, which has to be waited for on both sides and
// takes depth and stencil out of one word: Black Ops III's sun shadows (1600x1600
// at twice the title's size) took a Switch 2 5.4 to 5.9 ms of a 26 ms frame so.
// A blit of depth is not offered by it. So the copy is a triangle whose pixels
// fetch the depth and write it as their own; the values are the same.
#include "renderer_state.h"
#include "../../log.h"

#ifdef MW2_HAVE_VULKAN
#include "shaders/sharpen_shaders.inc"
#include "shaders/depth_copy_shaders.inc"

namespace vk::renderer::detail
{
    namespace
    {
        // A set is written again only when the frame that used it is done: more
        // sets than the frames in flight make copies.
        constexpr uint32_t kSets = 96, kMostInAFrame = 16, kMostOfScene = 28;
        struct Copier
        {
            VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
            VkPipelineLayout layout = VK_NULL_HANDLE;
            VkPipeline pipeline = VK_NULL_HANDLE, ofSamples = VK_NULL_HANDLE;   // out of a multisampled surface
            VkFormat format = VK_FORMAT_UNDEFINED;
            VkSampler sampler = VK_NULL_HANDLE;
            VkDescriptorPool pool = VK_NULL_HANDLE;
            VkDescriptorSet sets[kSets]{};
            uint32_t next = 0, inFrame = 0;
            uint64_t frame = UINT64_MAX;
            bool failed = false;
        };
        Copier d;

        VkShaderModule Module(const uint32_t* words, size_t bytes)
        {
            VkShaderModuleCreateInfo info{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
            info.codeSize = bytes;
            info.pCode = words;
            VkShaderModule module = VK_NULL_HANDLE;
            vkCreateShaderModule(g.device, &info, nullptr, &module);
            return module;
        }

        bool MakePipeline(VkFormat format, const uint32_t* words, size_t bytes, VkPipeline& pipeline);

        bool Make(VkFormat format)
        {
            VkDescriptorSetLayoutBinding binding{};
            binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            binding.descriptorCount = 1;
            binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            VkDescriptorSetLayoutCreateInfo setInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
            setInfo.bindingCount = 1;
            setInfo.pBindings = &binding;
            if (vkCreateDescriptorSetLayout(g.device, &setInfo, nullptr, &d.setLayout) != VK_SUCCESS) return false;
            const VkPushConstantRange range{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, 4 * sizeof(float) };
            VkPipelineLayoutCreateInfo layoutInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
            layoutInfo.setLayoutCount = 1;
            layoutInfo.pSetLayouts = &d.setLayout;
            layoutInfo.pushConstantRangeCount = 1;
            layoutInfo.pPushConstantRanges = &range;
            if (vkCreatePipelineLayout(g.device, &layoutInfo, nullptr, &d.layout) != VK_SUCCESS) return false;
            VkSamplerCreateInfo sampler{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
            sampler.magFilter = sampler.minFilter = VK_FILTER_NEAREST;
            sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            if (vkCreateSampler(g.device, &sampler, nullptr, &d.sampler) != VK_SUCCESS) return false;
            const VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kSets };
            VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
            poolInfo.maxSets = kSets;
            poolInfo.poolSizeCount = 1;
            poolInfo.pPoolSizes = &size;
            if (vkCreateDescriptorPool(g.device, &poolInfo, nullptr, &d.pool) != VK_SUCCESS) return false;
            VkDescriptorSetLayout layouts[kSets];
            for (VkDescriptorSetLayout& layout : layouts) layout = d.setLayout;
            VkDescriptorSetAllocateInfo allocate{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
            allocate.descriptorPool = d.pool;
            allocate.descriptorSetCount = kSets;
            allocate.pSetLayouts = layouts;
            if (vkAllocateDescriptorSets(g.device, &allocate, d.sets) != VK_SUCCESS) return false;
            d.format = format;
            return MakePipeline(format, kDepthCopyFragment, sizeof kDepthCopyFragment, d.pipeline);
        }

        bool MakePipeline(VkFormat format, const uint32_t* words, size_t bytes, VkPipeline& pipeline)
        {
            const VkShaderModule vertex = Module(kSharpenVertex, sizeof kSharpenVertex);
            const VkShaderModule fragment = Module(words, bytes);
            VkPipelineShaderStageCreateInfo stages[2]{};
            stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
            stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
            stages[0].module = vertex;
            stages[1].module = fragment;
            stages[0].pName = stages[1].pName = "main";
            VkPipelineVertexInputStateCreateInfo input{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
            VkPipelineInputAssemblyStateCreateInfo assembly{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
            assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            VkPipelineViewportStateCreateInfo viewport{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
            viewport.viewportCount = viewport.scissorCount = 1;
            VkPipelineRasterizationStateCreateInfo raster{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
            raster.polygonMode = VK_POLYGON_MODE_FILL;
            raster.lineWidth = 1.0f;
            VkPipelineMultisampleStateCreateInfo multisample{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
            multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
            VkPipelineDepthStencilStateCreateInfo depth{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
            depth.depthTestEnable = VK_TRUE;    // nothing is written without the test
            depth.depthWriteEnable = VK_TRUE;
            depth.depthCompareOp = VK_COMPARE_OP_ALWAYS;
            VkPipelineColorBlendStateCreateInfo blend{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
            const VkDynamicState dynamics[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
            VkPipelineDynamicStateCreateInfo dynamic{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
            dynamic.dynamicStateCount = 2;
            dynamic.pDynamicStates = dynamics;
            VkPipelineRenderingCreateInfoKHR rendering{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR };
            rendering.depthAttachmentFormat = rendering.stencilAttachmentFormat = format;
            VkGraphicsPipelineCreateInfo info{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
            info.pNext = &rendering;
            info.stageCount = 2;
            info.pStages = stages;
            info.pVertexInputState = &input;
            info.pInputAssemblyState = &assembly;
            info.pViewportState = &viewport;
            info.pRasterizationState = &raster;
            info.pMultisampleState = &multisample;
            info.pDepthStencilState = &depth;
            info.pColorBlendState = &blend;
            info.pDynamicState = &dynamic;
            info.layout = d.layout;
            const bool made = vertex && fragment &&
                vkCreateGraphicsPipelines(g.device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline) == VK_SUCCESS;
            if (vertex) vkDestroyShaderModule(g.device, vertex, nullptr);
            if (fragment) vkDestroyShaderModule(g.device, fragment, nullptr);
            if (!made) pipeline = VK_NULL_HANDLE;
            return made;
        }
    }

    bool SceneSamples()
    {
        return g.copyDrawn && !vk::pipeline::LegacyMode() && dispatch.beginRendering && dispatch.endRendering;
    }

    void DestroyDepthCopy()
    {
        if (d.ofSamples) vkDestroyPipeline(g.device, d.ofSamples, nullptr);
        if (d.pipeline) vkDestroyPipeline(g.device, d.pipeline, nullptr);
        if (d.pool) vkDestroyDescriptorPool(g.device, d.pool, nullptr);
        if (d.sampler) vkDestroySampler(g.device, d.sampler, nullptr);
        if (d.layout) vkDestroyPipelineLayout(g.device, d.layout, nullptr);
        if (d.setLayout) vkDestroyDescriptorSetLayout(g.device, d.setLayout, nullptr);
        d = Copier{};
    }

    // `rows` rows of `source`, `across` wide, from `at`, to (toX, toY) of `into`,
    // which goes from `before` to be read by shaders. In the title's units.
    // A scene drawn smaller than its surface (renderer_scene.cpp) is stretched
    // over them, each pixel the nearest one's depth; a multisampled one too, of
    // whose samples it is the first, as a resolve's is.
    // False with nothing recorded where it has to be a copy after all.
    bool DrawDepthCopy(Target& source, VkOffset2D at, Resolved& into, uint32_t toX, uint32_t toY, uint32_t across, uint32_t rows,
                       VkImageLayout before)
    {
        const bool smaller = DrawnSmaller(source), sampled = source.samples != VK_SAMPLE_COUNT_1_BIT;
        if (!g.copyDrawn || d.failed || !into.attachmentView || (sampled && !smaller) || source.format != into.format || vk::pipeline::LegacyMode() || !dispatch.beginRendering || !dispatch.endRendering)
            return false;
        if (!d.pipeline && !Make(source.format))
        {
            d.failed = true;
            LOGW("renderer: depth cannot be copied by drawing here; the copy engine does it");
            return false;
        }
        if (d.format != source.format) return false;
        if (d.frame != g.frames) { d.frame = g.frames; d.inFrame = 0; }
        if (d.inFrame >= (smaller ? kMostOfScene : kMostInAFrame)) return false;
        if (sampled && !d.ofSamples &&
            !MakePipeline(source.format, kDepthCopySamplesFragment, sizeof kDepthCopySamplesFragment, d.ofSamples))
            return false;
        d.inFrame++;
        if (!source.depthView)
        {
            VkImageViewCreateInfo view{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
            view.image = source.image;
            view.viewType = VK_IMAGE_VIEW_TYPE_2D;
            view.format = source.format;
            view.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
            if (vkCreateImageView(g.device, &view, nullptr, &source.depthView) != VK_SUCCESS)
            {
                source.depthView = VK_NULL_HANDLE;
                return false;
            }
        }
        const VkDescriptorSet set = d.sets[d.next++ % kSets];
        const int32_t scale = int32_t(source.scale);
        const VkRect2D area{ { int32_t(toX) * scale, int32_t(toY) * scale }, { across * source.scale, rows * source.scale } };
        // The first pixel read and how far the next is.
        struct { float x, y, acrossStep, downStep; } from{ float(at.x * scale - area.offset.x),
                                                           float(at.y * scale - area.offset.y), 1.0f, 1.0f };
        if (smaller)
        {
            // By the part's own share, which the scene's viewports are taken to it by:
            // no filter reads past the texel, so nothing is left off at the edge.
            from.acrossStep = float(source.drawnWidth) / float(g.scene.width);
            from.downStep = float(source.drawnHeight) / float(g.scene.height);
            from.x = float(at.x * scale) * from.acrossStep - float(area.offset.x) * from.acrossStep;
            from.y = float(at.y * scale) * from.downStep - float(area.offset.y) * from.downStep;
        }
        const VkPipelineLayout pipelineLayout = static_cast<VkPipelineLayout>(vk::pipeline::Layout());
        const VkDescriptorSet textures = static_cast<VkDescriptorSet>(vk::textures::Set()), memory = g.slots[g.slot].memorySet;
        const uint32_t dynamicOffsets = DynamicOffsets();
        Record([=, device = g.device, layout = d.layout, pipeline = sampled ? d.ofSamples : d.pipeline, sampler = d.sampler, view = source.depthView,
                image = source.image, target = into.image, targetView = into.attachmentView](VkCommandBuffer command) {
            const VkDescriptorImageInfo read{ sampler, view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
            VkWriteDescriptorSet write{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            write.dstSet = set;
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.pImageInfo = &read;
            vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
            // After the draws that made the depth, and those that read the last copy.
            Barrier(command, image, kDepthAspects, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_ACCESS_SHADER_READ_BIT, kDepthStages, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            Barrier(command, target, kDepthAspects, before, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                    0, kDepthAccess, ReadStages() | kDepthStages, kDepthStages);
            VkRenderingAttachmentInfoKHR depth{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR };
            depth.imageView = targetView;
            depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            depth.loadOp = before == VK_IMAGE_LAYOUT_UNDEFINED ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_LOAD;
            depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfoKHR rendering{ VK_STRUCTURE_TYPE_RENDERING_INFO_KHR };
            rendering.renderArea = area;
            rendering.layerCount = 1;
            rendering.pDepthAttachment = &depth;
            rendering.pStencilAttachment = &depth;
            dispatch.beginRendering(command, &rendering);
            const VkViewport viewport{ float(area.offset.x), float(area.offset.y), float(area.extent.width), float(area.extent.height), 0, 1 };
            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            vkCmdSetViewport(command, 0, 1, &viewport);
            vkCmdSetScissor(command, 0, 1, &area);
            vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
            vkCmdPushConstants(command, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof from, &from);
            vkCmdDraw(command, 3, 1, 0, 0);
            dispatch.endRendering(command);
            Barrier(command, target, kDepthAspects, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_ACCESS_SHADER_READ_BIT, kDepthStages, ReadStages());
            Barrier(command, image, kDepthAspects, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 0, kDepthAccess, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                    kDepthStages);
            // The sets every draw reads through, bound once a command buffer
            // (BeginSegmentBuffer), went with the other layout.
            const VkDescriptorSet sets[2] = { textures, memory };
            const uint32_t nowhere[3] = { 0, 0, 0 };
            vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, bindings::kTextureSet, 2, sets,
                                    dynamicOffsets, nowhere);
        });
        // And nothing else the draws before had set can be counted on.
        g.bound = detail::State::Bound{};
        return true;
    }
}
#endif
