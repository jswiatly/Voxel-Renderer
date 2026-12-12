#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#define VMA_IMPLEMENTATION
#include "vk_mem_alloc.h"

#include "core/Engine.hpp"
#include "renderer/Vertex.hpp"
#include "scene/Sky.hpp"
#include "scene/Terrain.hpp"
#include "scene/TerrainParams.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include "scene/PlayerBlock.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <vector>

#include <chrono>

#ifdef NDEBUG
const bool enableValidationLayers = false;
#else
const bool enableValidationLayers = true;
#endif

void Engine::run() {
    m_input.init(window_.handle());
    initVulkan();
    mainLoop();
    cleanup();
}

void Engine::initVulkan() {
    VkDebugUtilsMessengerCreateInfoEXT debugCreateInfo{};
    const VkDebugUtilsMessengerCreateInfoEXT* pDebugInfo = nullptr;
    if (enableValidationLayers) {
        debugCreateInfo = m_validationLog.makeCreateInfo();
        pDebugInfo = &debugCreateInfo;
    }
    m_context.init(window_, enableValidationLayers, pDebugInfo);
    if (enableValidationLayers)
        m_validationLog.setup(m_context.instance());

    m_swapchain.init(m_context, window_);
    m_pipeline.init(m_context, m_swapchain.imageFormat(), m_swapchain.depthFormat());
    m_swapchain.createFramebuffers(m_pipeline.renderPass());
    m_skybox.init(m_context, m_pipeline.renderPass());
    m_water.init(m_context, m_pipeline.renderPass());
    m_texture.init(m_context, TEXTURE_PATHS);
    DumpVMAMemoryStats(m_context.allocator(), "vma_stats_init.json");
    // loadTerrain(m_worldSize, m_seed);

    /*
    m_entities = {
        Entity({-3.0f, 100.0f, -6.0f}),
        Entity({0.0f, 100.0f, -8.0f}),
        Entity({3.0f, 100.0f, -6.0f}),
    };
    */
    const BlockMeshData block = buildBlockMesh({0.8f, 1.8f, 0.8f}, {0.9f, 0.25f, 0.2f});
    m_playerMesh.init(m_context, block.vertices, block.indices);
    m_imgui.init(m_context, window_, m_pipeline.renderPass());
    m_renderer.init(m_context, window_, m_swapchain, m_pipeline, m_chunks, m_imgui, m_skybox, m_texture, m_waterChunks,
                    m_water);
}

void Engine::loadTerrain(int size, int seed) {
    TerrainParams params;
    params.worldSize = size;
    params.seed = seed;
    m_world.clear();
    std::vector<Chunk> chunks = generateChunkedTerrain(m_world, params);
    m_chunks.reserve(chunks.size());
    m_waterChunks.reserve(chunks.size());
    for (Chunk& c : chunks) {
        if (!c.vertices.empty()) {
            m_chunks.emplace_back();
            m_chunks.back().init(m_context, c.vertices, c.indices);
            m_chunks.back().setCenter(c.center);
        }
        if (!c.waterVertices.empty()) {
            m_waterChunks.emplace_back();
            m_waterChunks.back().init(m_context, c.waterVertices, c.waterIndices);
            m_waterChunks.back().setCenter(c.center);
        }
    }
}

void Engine::regenerateTerrain() {
    vkDeviceWaitIdle(m_context.device());
    for (Mesh& m : m_chunks)
        m.cleanup();
    m_chunks.clear();
    for (Mesh& m : m_waterChunks)
        m.cleanup();
    m_waterChunks.clear();
    loadTerrain(m_worldSize, m_seed);
}

void Engine::mainLoop() {
    while (!window_.shouldClose()) {
        auto frameStart = std::chrono::high_resolution_clock::now();

        glfwPollEvents();
        time.update();

        constexpr float DAY_LENGTH_GAME_SECONDS = 86400.0f; // DEFAULT: 86400
        if (!m_manualTime) {
            m_timeOfDay = std::fmod(static_cast<float>(time.getGameTimeSeconds()), DAY_LENGTH_GAME_SECONDS) /
                          DAY_LENGTH_GAME_SECONDS;
        }
        m_skyColor = getSkyColor(m_timeOfDay);

        m_imgui.newFrame();
        const Renderer::FrameStats& rendererStats = m_renderer.getFrameStats();

        ImGuiLayer::RenderStats stats{
            .terrainChunksDrawn = rendererStats.terrainChunksDrawn,
            .terrainChunksTotal = static_cast<uint32_t>(m_chunks.size()),
            .waterChunksDrawn = rendererStats.waterChunksDrawn,
            .waterChunksTotal = static_cast<uint32_t>(m_waterChunks.size()),
            .sceneDrawCalls = rendererStats.sceneDrawCalls,
            .cpuTimeMs = m_cpuTimeMs,
            .gpuTimeMs = m_renderer.getGpuTime(),
        };

        m_imgui.draw(camera, m_timeOfDay, m_manualTime, m_manualTOD, m_skyColor, stats, m_renderDistance, m_fogEnabled,
                     m_seed, m_worldSize, m_regenerate);
        m_validationLog.drawImGuiWindow();
        m_imgui.render();

        // Clamp dt so a hitch (e.g. the synchronous terrain generation/regeneration below,
        // which can stall the main thread for a while) doesn't turn into one gigantic physics
        // step. An unclamped dt let gravity move the player far enough in a single frame to
        // tunnel past the whole world and land on World::getBlock()'s "always solid below
        // MIN_Y" bedrock fallback, teleporting the player to a wildly negative Y.
        constexpr float MAX_FRAME_DT = 0.1f; // seconds
        const float dt = std::min(time.getDeltaTime(), MAX_FRAME_DT);

        m_input.process(window_.handle(), camera, m_playerController, dt);
        if (m_regenerate) {
            regenerateTerrain();
            m_regenerate = false;
        }

        m_playerController.update(dt, m_world);
        for (Entity& entity : m_entities)
            entity.update(dt, m_world);

        camera.position = m_playerController.getPosition();

        glm::mat4 view = camera.getViewMatrix();
        glm::mat4 proj = glm::perspective(
            glm::radians(45.0f), m_swapchain.extent().width / (float)m_swapchain.extent().height, 0.1f, 2048.0f);
        proj[1][1] *= -1;
        UniformBufferObject ubo{};
        ubo.view = view;
        ubo.proj = proj;
        ubo.sunDir = glm::vec4(getSunDirection(m_timeOfDay), m_fogEnabled ? 1.0f : 0.0f);
        ubo.sunColor = glm::vec4(getSunColor(m_timeOfDay), 0.35f);
        ubo.camPosTime = glm::vec4(glm::vec3(glm::inverse(view)[3]), static_cast<float>(time.getRealTimeSeconds()));
        m_renderer.setRenderDistance(m_renderDistance);
        constexpr glm::vec3 PLAYER_EYE_OFFSET{0.0f, 0.8f, 0.0f};
        m_renderer.setPlayer(&m_playerMesh, camera.position - PLAYER_EYE_OFFSET, camera.thirdPerson);
        std::vector<glm::vec3> entityPositions;
        entityPositions.reserve(m_entities.size());
        for (const Entity& entity : m_entities)
            entityPositions.push_back(entity.getPosition());
        m_renderer.setEntities(&m_playerMesh, entityPositions);
        m_renderer.drawFrame(ubo, m_skyColor);

        auto frameEnd = std::chrono::high_resolution_clock::now();
        m_cpuTimeMs = std::chrono::duration<float, std::milli>(frameEnd - frameStart).count();
    }

    vkDeviceWaitIdle(m_context.device());
}

void Engine::cleanup() {
    m_renderer.cleanup();
    m_swapchain.cleanup();
    m_imgui.cleanup();
    m_skybox.cleanup();
    m_water.cleanup();
    m_pipeline.cleanup();
    for (Mesh& m : m_chunks)
        m.cleanup();
    for (Mesh& m : m_waterChunks)
        m.cleanup();
    m_playerMesh.cleanup();
    m_texture.cleanup();
    m_validationLog.cleanup(m_context.instance());
    m_context.cleanup();
}

void Engine::DumpVMAMemoryStats(VmaAllocator allocator, const char* filename) {
    char* statsString = nullptr;
    vmaBuildStatsString(allocator, &statsString, VK_TRUE);

    std::ofstream outFile(filename);
    if (outFile.is_open()) {
        outFile << statsString;
        outFile.close();
        std::cout << "VMA stats saved to: " << filename << std::endl;
    } else {
        std::cerr << "ERROR: Cant open save file!" << std::endl;
    }

    vmaFreeStatsString(allocator, statsString);
}
