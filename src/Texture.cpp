// SPDX-License-Identifier: MIT
// Copyright (c) 2021-2026 L'Atelier Artefact & Leo Becker
// adapted for Lampe by Leo Becker, 2026
//
// Ported from LoadTextureFromFile in Stacato's src/Gui/Assets/Images.cpp. What changed: in namespace Lampe, it fills
// a Lampe::Texture; it refuses to run without a current OpenGL context and logs why it fails; out is written only
// when the load succeeded; freeTexture() is new. Stacato's icons and their load() stay in Stacato.

#include <Lampe/Texture.hpp>

#include "Log_Private.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/glad.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace Lampe {

	// Simple helper function to load an image into a OpenGL texture with common settings
	bool loadTexture(const char* path, Texture& out){

		if(path == nullptr) return false;
		if(glfwGetCurrentContext() == nullptr){
			Detail::log(LogLevel::Error, "Texture %s not loaded: no OpenGL context (call it while Lampe::run() runs)", path);
			return false;
		}

		// Load from file
		int width = 0, height = 0;
		unsigned char* image_data = stbi_load(path, &width, &height, NULL, 4);
		if (image_data == NULL) {
			Detail::log(LogLevel::Error, "Texture %s not loaded: %s", path, stbi_failure_reason());
			return false;
		}

		// Create a OpenGL texture identifier
		GLuint textureID = 0;
		glGenTextures(1, &textureID);
		glBindTexture(GL_TEXTURE_2D, textureID);

		// Setup filtering parameters for display
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); // This is required on WebGL for non power-of-two textures
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); // Same

		// Upload pixels into texture
	#if defined(GL_UNPACK_ROW_LENGTH) && !defined(__EMSCRIPTEN__)
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	#endif
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, image_data);
		stbi_image_free(image_data);

		out.width = width;
		out.height = height;
		out.id = textureID;
		return true;
	}

	void freeTexture(Texture& texture){
		if(texture.id != 0 && glfwGetCurrentContext() != nullptr){
			GLuint textureID = texture.id;
			glDeleteTextures(1, &textureID);
		}
		texture = Texture{};
	}

}
