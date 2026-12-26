// Shade where surfaces meet (MW2_AMBIENT): corners, the feet of the dead, the
// gap under a door. The title's light comes from light maps with a texel to a
// foot or two and a grid for what moves, and neither knows of anything
// smaller; this works it out of the scene's depth, each frame.
//
// It is laid on where the title copies its scene's depth out for its own use:
// all that is solid has been drawn by then, and none of the smoke, glass and
// fire. A picture half the scene's size gets the shade (ambient.frag), and a
// second draw smooths it and multiplies the scene by it (ambient_apply.frag).
// Neither uses anything of the title's but that depth.
#include "renderer_state.h"
#include "../../env.h"
#include "../../log.h"

#include <algorithm>

#ifdef MW2_HAVE_VULKAN
#include "shaders/sharpen_shaders.inc"
#include "shaders/ambient_shaders.inc"

namespace vk::renderer::detail
{
    namespace
    {
        constexpr VkFormat kDepthFormat = VK_FORMAT_R32_SFLOAT, kShadeFormat = VK_FORMAT_R32_UINT;
        // A set is written again only once the frame that used it is done.
        constexpr uint32_t kSets = 36;

        struct Ambient
        {
            VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
            VkPipelineLayout layout = VK_NULL_HANDLE;
            VkPipeline halve = VK_NULL_HANDLE, shade = VK_NULL_HANDLE, apply = VK_NULL_HANDLE;
            VkFormat applyFormat = VK_FORMAT_UNDEFINED;
            VkSampleCountFlagBits applySamples = VK_SAMPLE_COUNT_1_BIT;
            VkSampler sampler = VK_NULL_HANDLE;
            VkDescriptorPool pool = VK_NULL_HANDLE;
            VkDescriptorSet sets[kSets]{};
            uint32_t next = 0;
            struct Picture { VkImage image = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; };
            Picture depth, light;       // half the scene's size
            uint32_t width = 0, height = 0;
            uint64_t frame = UINT64_MAX;
            bool failed = false;
        };
        Ambient a;

        struct Push { float v[8]; };

        // How it looks: in world units where a length is meant.
        struct Look { float radius, dark, gone, hands, near, tanX, tanY; bool alone; };
        const Look& TheLook()
        {
            static const Look look = [] {
                Look l{};
                l.radius = float(env::Real("MW2_AMBIENT_RADIUS", 42.0));
                l.dark = float(env::Real("MW2_AMBIENT_DARK", 2.2));
                l.gone = float(env::Real("MW2_AMBIENT_GONE", 2600.0));
                l.near = float(env::Real("MW2_AMBIENT_NEAR", 4.0));
                l.hands = float(env::Real("MW2_AMBIENT_HANDS", 0.2));
                // Sixty-five degrees across a 4:3 picture, the title's, widened to 16:9.
                l.tanX = 0.8494f;
                l.tanY = 0.4778f;
                l.alone = env::Number("MW2_AMBIENT", 0) == 2;
                return l;
            }();
            return look;
        }

        VkShaderModule Module(const uint32_t* words, size_t bytes)
        {
            VkShaderModuleCreateInfo info{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
            info.codeSize = bytes;
            info.pCode = words;
            VkShaderModule module = VK_NULL_HANDLE;
            vkCreateShaderModule(g.device, &info, nullptr, &module);
            return module;
        }

        bool MakeLayout()
        {
            VkDescriptorSetLayoutBinding bindings[2]{};
            for (uint32_t i = 0; i < 2; i++)
            {
                bindings[i].binding = i;
                bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                bindings[i].descriptorCount = 1;
                bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            }
            VkDescriptorSetLayoutCreateInfo setInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
            setInfo.bindingCount = 2;
            setInfo.pBindings = bindings;
            if (vkCreateDescriptorSetLayout(g.device, &setInfo, nullptr, &a.setLayout) != VK_SUCCESS) return false;
            const VkPushConstantRange range{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push) };
            VkPipelineLayoutCreateInfo layoutInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
            layoutInfo.setLayoutCount = 1;
            layoutInfo.pSetLayouts = &a.setLayout;
            layoutInfo.pushConstantRangeCount = 1;
            layoutInfo.pPushConstantRanges = &range;
            if (vkCreatePipelineLayout(g.device, &layoutInfo, nullptr, &a.layout) != VK_SUCCESS) return false;
            VkSamplerCreateInfo sampler{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
            sampler.magFilter = sampler.minFilter = VK_FILTER_NEAREST;
            sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            if (vkCreateSampler(g.device, &sampler, nullptr, &a.sampler) != VK_SUCCESS) return false;
            const VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * kSets };
            VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
            poolInfo.maxSets = kSets;
            poolInfo.poolSizeCount = 1;
            poolInfo.pPoolSizes = &size;
            if (vkCreateDescriptorPool(g.device, &poolInfo, nullptr, &a.pool) != VK_SUCCESS) return false;
            VkDescriptorSetLayout layouts[kSets];
            for (VkDescriptorSetLayout& layout : layouts) layout = a.setLayout;
            VkDescriptorSetAllocateInfo allocate{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
            allocate.descriptorPool = a.pool;
            allocate.descriptorSetCount = kSets;
            allocate.pSetLayouts = layouts;
            return vkAllocateDescriptorSets(g.device, &allocate, a.sets) == VK_SUCCESS;
        }

        VkPipeline MakePipeline(const uint32_t* words, size_t bytes, VkFormat format, VkSampleCountFlagBits samples, bool multiply)
        {
            const VkShaderModule vertex = Module(kSharpenVertex, sizeof kSharpenVertex), fragment = Module(words, bytes);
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
            multisample.rasterizationSamples = samples;
            VkPipelineColorBlendAttachmentState attachment{};
            attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | (format == kShadeFormat || format == kDepthFormat ? 0 : VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT);
            attachment.blendEnable = multiply;
            attachment.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
            attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ZERO;
            attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
            attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            VkPipelineColorBlendStateCreateInfo blend{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
            blend.attachmentCount = 1;
            blend.pAttachments = &attachment;
            const VkDynamicState dynamics[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
            VkPipelineDynamicStateCreateInfo dynamic{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
            dynamic.dynamicStateCount = 2;
            dynamic.pDynamicStates = dynamics;
            VkPipelineRenderingCreateInfoKHR rendering{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR };
            rendering.colorAttachmentCount = 1;
            rendering.pColorAttachmentFormats = &format;
            VkGraphicsPipelineCreateInfo info{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
            info.pNext = &rendering;
            info.stageCount = 2;
            info.pStages = stages;
            info.pVertexInputState = &input;
            info.pInputAssemblyState = &assembly;
            info.pViewportState = &viewport;
            info.pRasterizationState = &raster;
            info.pMultisampleState = &multisample;
            info.pColorBlendState = &blend;
            info.pDynamicState = &dynamic;
            info.layout = a.layout;
            VkPipeline pipeline = VK_NULL_HANDLE;
            if (!vertex || !fragment ||
                vkCreateGraphicsPipelines(g.device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline) != VK_SUCCESS)
                pipeline = VK_NULL_HANDLE;
            if (vertex) vkDestroyShaderModule(g.device, vertex, nullptr);
            if (fragment) vkDestroyShaderModule(g.device, fragment, nullptr);
            return pipeline;
        }

        void DropShade()
        {
            for (Ambient::Picture* p : { &a.depth, &a.light })
            {
                if (p->view) vkDestroyImageView(g.device, p->view, nullptr);
                if (p->image) vkDestroyImage(g.device, p->image, nullptr);
                if (p->memory) vkFreeMemory(g.device, p->memory, nullptr);
                *p = {};
            }
            a.width = a.height = 0;
        }

        bool MakePicture(Ambient::Picture& p, VkFormat format, uint32_t width, uint32_t height)
        {
            VkImageCreateInfo info{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
            info.imageType = VK_IMAGE_TYPE_2D;
            info.format = format;
            info.extent = { width, height, 1 };
            info.mipLevels = info.arrayLayers = 1;
            info.samples = VK_SAMPLE_COUNT_1_BIT;
            info.tiling = VK_IMAGE_TILING_OPTIMAL;
            info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            if (vkCreateImage(g.device, &info, nullptr, &p.image) != VK_SUCCESS) return false;
            VkMemoryRequirements needs{};
            vkGetImageMemoryRequirements(g.device, p.image, &needs);
            VkMemoryDedicatedAllocateInfo alone{ VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO };
            alone.image = p.image;
            VkMemoryAllocateInfo allocate{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
            if (g.compress) allocate.pNext = &alone;
            allocate.allocationSize = needs.size;
            allocate.memoryTypeIndex = FindMemory(needs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            if (allocate.memoryTypeIndex == UINT32_MAX ||
                vkAllocateMemory(g.device, &allocate, nullptr, &p.memory) != VK_SUCCESS ||
                vkBindImageMemory(g.device, p.image, p.memory, 0) != VK_SUCCESS)
                return false;
            VkImageViewCreateInfo view{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
            view.image = p.image;
            view.viewType = VK_IMAGE_VIEW_TYPE_2D;
            view.format = format;
            view.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            return vkCreateImageView(g.device, &view, nullptr, &p.view) == VK_SUCCESS;
        }

        bool MakeShade(uint32_t width, uint32_t height)
        {
            if (a.light.view && a.width == width && a.height == height) return true;
            if (a.light.image) RetireBeforeDestroy();
            DropShade();
            if (!MakePicture(a.depth, kDepthFormat, width, height) || !MakePicture(a.light, kShadeFormat, width, height)) return false;
            a.width = width;
            a.height = height;
            return true;
        }

        void Set(VkDevice device, VkDescriptorSet set, VkSampler sampler, VkImageView first, VkImageView second)
        {
            const VkDescriptorImageInfo images[2] = { { sampler, first, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
                                                      { sampler, second, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
            VkWriteDescriptorSet writes[2]{};
            for (uint32_t i = 0; i < 2; i++)
            {
                writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[i].dstSet = set;
                writes[i].dstBinding = i;
                writes[i].descriptorCount = 1;
                writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                writes[i].pImageInfo = &images[i];
            }
            vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
        }

        // One triangle over `extent` of `into`.
        void Triangle(VkCommandBuffer command, VkImageView into, VkExtent2D extent, bool keep, VkPipeline pipeline,
                      VkPipelineLayout layout, VkDescriptorSet set, const Push& push)
        {
            VkRenderingAttachmentInfoKHR attachment{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR };
            attachment.imageView = into;
            attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            attachment.loadOp = keep ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfoKHR rendering{ VK_STRUCTURE_TYPE_RENDERING_INFO_KHR };
            rendering.renderArea.extent = extent;
            rendering.layerCount = 1;
            rendering.colorAttachmentCount = 1;
            rendering.pColorAttachments = &attachment;
            dispatch.beginRendering(command, &rendering);
            const VkViewport viewport{ 0, 0, float(extent.width), float(extent.height), 0, 1 };
            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            vkCmdSetViewport(command, 0, 1, &viewport);
            vkCmdSetScissor(command, 0, 1, &rendering.renderArea);
            vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
            vkCmdPushConstants(command, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push);
            vkCmdDraw(command, 3, 1, 0, 0);
            dispatch.endRendering(command);
        }
    }

    void DestroyAmbient()
    {
        DropShade();
        if (a.halve) vkDestroyPipeline(g.device, a.halve, nullptr);
        if (a.shade) vkDestroyPipeline(g.device, a.shade, nullptr);
        if (a.apply) vkDestroyPipeline(g.device, a.apply, nullptr);
        if (a.pool) vkDestroyDescriptorPool(g.device, a.pool, nullptr);
        if (a.sampler) vkDestroySampler(g.device, a.sampler, nullptr);
        if (a.layout) vkDestroyPipelineLayout(g.device, a.layout, nullptr);
        if (a.setLayout) vkDestroyDescriptorSetLayout(g.device, a.setLayout, nullptr);
        a = Ambient{};
    }

    // After the resolve of a depth surface, `copy` being what it was resolved
    // into and no pass open. Once a frame, for the scene's.
    void ShadeWhereSurfacesMeet(const Target& depth, const Resolved& copy)
    {
        static const bool on = env::Number("MW2_AMBIENT", 0) != 0;
        if (!on || a.failed || a.frame == g.frames || vk::pipeline::LegacyMode() || !dispatch.beginRendering ||
            !copy.view || copy.width < 480 || copy.height < 270 || copy.scale != depth.scale)
            return;
        // The colour that goes with it: what was drawn into last, of its size,
        // and with the world in it.
        Target* const colour = FindTarget(g.currentColourKey);
        if (!colour || colour->depth || colour->width != depth.width || colour->height != depth.height ||
            colour->samples != depth.samples || colour->scale != depth.scale || colour->colourDrawsThisFrame < 24 ||
            colour->drawnWidth != depth.drawnWidth || colour->drawnHeight != depth.drawnHeight)
            return;
        a.frame = g.frames;
        const VkExtent2D whole{ std::min(copy.width, colour->width) * colour->scale,
                                std::min(copy.height, colour->height) * colour->scale };
        // The part of its surface the scene is in, where it is drawn smaller
        // (renderer_scene.cpp). The copy of its depth has been stretched over
        // the whole. The small pictures stay as large as the whole scene's.
        const bool smaller = DrawnSmaller(*colour);
        const float stretch[2] = { smaller ? float(g.scene.width) / float(colour->drawnWidth) : 1.0f,
                                   smaller ? float(g.scene.height) / float(colour->drawnHeight) : 1.0f };
        const VkExtent2D scene{ smaller ? std::min(whole.width, colour->drawnWidth * colour->scale) : whole.width,
                                smaller ? std::min(whole.height, colour->drawnHeight * colour->scale) : whole.height };
        const VkExtent2D half{ (scene.width + 1) / 2, (scene.height + 1) / 2 };
        if (a.apply && (a.applyFormat != colour->format || a.applySamples != colour->samples))
        {
            RetireBeforeDestroy();
            vkDestroyPipeline(g.device, a.apply, nullptr);
            a.apply = VK_NULL_HANDLE;
        }
        if ((!a.layout || !a.pool) && !MakeLayout()) a.failed = true;
        if (!a.failed && !a.halve)
            a.halve = MakePipeline(kAmbientDepthFragment, sizeof kAmbientDepthFragment, kDepthFormat, VK_SAMPLE_COUNT_1_BIT, false);
        if (!a.failed && !a.shade)
            a.shade = MakePipeline(kAmbientFragment, sizeof kAmbientFragment, kShadeFormat, VK_SAMPLE_COUNT_1_BIT, false);
        if (!a.failed && !a.apply)
        {
            a.apply = MakePipeline(kAmbientApplyFragment, sizeof kAmbientApplyFragment, colour->format, colour->samples,
                                   !TheLook().alone);
            a.applyFormat = colour->format;
            a.applySamples = colour->samples;
            LOGI("renderer: shade where surfaces meet, over the %ux%u scene (MW2_AMBIENT)", scene.width, scene.height);
        }
        if (a.failed || !a.halve || !a.shade || !a.apply || !MakeShade((whole.width + 1) / 2, (whole.height + 1) / 2))
        {
            a.failed = true;
            LOGW("renderer: no shade where surfaces meet: it cannot be made on this device");
            return;
        }
        const Look& look = TheLook();
        const VkDescriptorSet zeroth = a.sets[a.next % kSets], first = a.sets[(a.next + 1) % kSets], second = a.sets[(a.next + 2) % kSets];
        a.next += 3;
        const Push shade{ { 1.0f / float(scene.width), 1.0f / float(scene.height), look.tanX, look.tanY,
                            look.radius / look.near, look.dark, look.gone / look.near, look.hands } };
        const Push halve{ { stretch[0], stretch[1] } };
        const Push apply{ { 1.0f / float(a.width), 1.0f / float(a.height), look.hands, look.alone ? 1.0f : 0.0f, stretch[0], stretch[1] } };
        const VkPipelineLayout pipelineLayout = static_cast<VkPipelineLayout>(vk::pipeline::Layout());
        const VkDescriptorSet textures = static_cast<VkDescriptorSet>(vk::textures::Set()), memory = g.slots[g.slot].memorySet;
        const uint32_t dynamicOffsets = DynamicOffsets();
        // One of the two small pictures drawn, and then read.
        const auto draw = [device = g.device, layout = a.layout, sampler = a.sampler, half](VkCommandBuffer command, const Ambient::Picture& into,
                              VkPipeline pipeline, VkDescriptorSet set, VkImageView from, const Push& push) {
            Set(device, set, sampler, from, from);
            Barrier(command, into.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
            Triangle(command, into.view, half, false, pipeline, layout, set, push);
            Barrier(command, into.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        };
        Record([=, pipeline = a.halve, from = copy.view, into = a.depth](VkCommandBuffer command) { draw(command, into, pipeline, zeroth, from, halve); });
        PassTimesMark("shade where surfaces meet: the depth, halved %ux%u", half.width, half.height);
        Record([=, pipeline = a.shade, from = a.depth.view, into = a.light](VkCommandBuffer command) { draw(command, into, pipeline, first, from, shade); });
        PassTimesMark("shade where surfaces meet: the shade %ux%u", half.width, half.height);
        Record([=, device = g.device, layout = a.layout, applyPipeline = a.apply, sampler = a.sampler,
                depthView = copy.view, shadeView = a.light.view, into = colour->view](VkCommandBuffer command) {
            Set(device, second, sampler, shadeView, depthView);
            // The scene's own draws first.
            VkMemoryBarrier drawn{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
            drawn.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            drawn.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                 VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 1, &drawn, 0, nullptr, 0, nullptr);
            Triangle(command, into, scene, true, applyPipeline, layout, second, apply);
            // The sets every draw reads through went with the other layout.
            const VkDescriptorSet sets[2] = { textures, memory };
            const uint32_t nowhere[3] = { 0, 0, 0 };
            vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, bindings::kTextureSet, 2, sets,
                                    dynamicOffsets, nowhere);
        });
        g.bound = detail::State::Bound{};
        PassTimesMark("shade where surfaces meet: laid on %ux%u", scene.width, scene.height);
    }
}
#endif
