#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <blend2d/blend2d.h>
#include <GLFW/glfw3.h>

#include <iostream>
#include <vector>
#include <cmath>

// Helper function to upload a Blend2D image to an OpenGL texture
void UpdateGLTexture(GLuint texID, const BLImage& img) {
    BLImageData data;
    if (img.get_data(&data) == BL_SUCCESS) {
        glBindTexture(GL_TEXTURE_2D, texID);
        // Blend2D outputs PRGB32 (Premultiplied ARGB) natively, which maps to BGRA in OpenGL
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, data.size.w, data.size.h, 0,
                     GL_BGRA, GL_UNSIGNED_BYTE, data.pixel_data);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
}

int main() {
    // 1. Initialize GLFW & OpenGL
    if (!glfwInit()) return -1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "Fireloom Boolean Tester", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1); // Enable vsync

    // 2. Initialize ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    ImGui::StyleColorsDark();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // 3. Initialize Blend2D Image and OpenGL Texture
    int canvasWidth = 800;
    int canvasHeight = 600;
    BLImage blImage(canvasWidth, canvasHeight, BL_FORMAT_PRGB32);

    GLuint glTexture;
    glGenTextures(1, &glTexture);

    // Buffers for user SVG path input
    char pathA[512] = "M 100 100 L 300 100 L 200 300 Z";
    char pathB[512] = "M 150 150 L 350 150 L 250 350 Z";

    auto ct = 0;

    // 4. Main Application Loop
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        // Start ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // --- Render Vector Data with Blend2D ---
        BLContext ctx(blImage);
        ctx.clear_all(); // Clear to transparent
        ctx.set_fill_style(BLRgba32(0xFF1E1E1E)); // Dark background
        ctx.fill_all();

        ct++;
        auto posX = std::sin(std::fmod(double(ct) / 30.0, 3.1416)) * 3.0;

        BLPath bpA, bpB;
        bpA.add_circle(BLCircle(150 + posX * 100, 200, 80));
        bpB.add_circle(BLCircle(300, 300, 80));

        // TODO: Pass bpA and bpB to your flbool library here,
        // compute the boolean result, and generate a new result BLPath.
        // For now, we just draw the raw inputs to verify the setup.

        // Draw Path A (Semi-transparent Red)
        ctx.set_fill_style(BLRgba32(0x88FF0000));
        ctx.fill_path(bpA);
        ctx.set_stroke_style(BLRgba32(0xFFFF0000));
        ctx.stroke_path(bpA);

        // Draw Path B (Semi-transparent Blue)
        ctx.set_fill_style(BLRgba32(0x880000FF));
        ctx.fill_path(bpB);
        ctx.set_stroke_style(BLRgba32(0xFF0000FF));
        ctx.stroke_path(bpB);

        ctx.end(); // Must end context before accessing pixel data

        // Upload new vector render to GPU
        UpdateGLTexture(glTexture, blImage);

        // --- Build ImGui UI ---
        ImGui::Begin("Boolean Controls");
        ImGui::Text("Enter SVG Paths:");
        ImGui::InputText("Path A", pathA, IM_ARRAYSIZE(pathA));
        ImGui::InputText("Path B", pathB, IM_ARRAYSIZE(pathB));

        if (ImGui::Button("Run Intersection")) {
            // Trigger your flbool engine
        }
        ImGui::SameLine();
        if (ImGui::Button("Run Union")) {
            // Trigger your flbool engine
        }
        ImGui::End();

        ImGui::Begin("Canvas");
        // Display the OpenGL texture containing our Blend2D render
        ImGui::Image((void*)(intptr_t)glTexture, ImVec2(canvasWidth, canvasHeight));
        ImGui::End();

        // --- Render to Screen ---
        ImGui::Render();
        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    // 5. Cleanup
    glDeleteTextures(1, &glTexture);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();

    return 0;
}
