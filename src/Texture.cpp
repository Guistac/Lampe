// SPDX-License-Identifier: MIT
// Copyright (c) 2021-2026 L'Atelier Artefact & Leo Becker
// adapted for Lampe by Leo Becker, 2026
//
// loadTexture() is ported from LoadTextureFromFile in Stacato's src/Gui/Assets/Images.cpp. What changed: in
// namespace Lampe, it fills a Lampe::Texture; it refuses to run without a current OpenGL context and logs why it
// fails; out is written only when the load succeeded; the texture is known to Lampe until freed. Written for Lampe:
// updateTexture(), planUnpack(), the list of made textures, freeTexture() and freeAllTextures(). Stacato's icons and
// their load() stay in Stacato.

#include <Lampe/Texture.hpp>

#include "Log_Private.hpp"
#include "Texture_Private.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/glad.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace Lampe {

	namespace {

		// A texture Lampe made and the app has not freed. The serial tells it from a later texture that OpenGL gave
		// the same id (after a freeTexture() through a copy of the value, or in a later run()).
		struct MadeTexture {
			GLuint id = 0;
			uint64_t serial = 0;
			int width = 0;
			int height = 0;
			PixelLayout layout = PixelLayout::RGBA32;
		};

		std::vector<MadeTexture> g_madeTextures;   // a few dozen at most: searched front to back
		uint64_t g_nextSerial = 1;                 // never 0, never reused

		MadeTexture* findMade(const Texture& texture){
			if(texture.id == 0 || texture.serial == 0) return nullptr;
			for(MadeTexture& made : g_madeTextures){
				if(made.id == texture.id && made.serial == texture.serial) return &made;
			}
			return nullptr;
		}

		MadeTexture& addMade(GLuint id, int width, int height, PixelLayout layout){
			g_madeTextures.push_back(MadeTexture{id, g_nextSerial++, width, height, layout});
			return g_madeTextures.back();
		}

		// Linear filtering and clamped edges, on the bound texture (loadTexture()'s settings)
		void setFilteringAndEdges(){
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		}

		// ImGui's shader reads R, G, B and A. A grey texture has R only (G and B read 0, which draws it red), so R is
		// read for all three and A is 1; the others read their own channel (an RGB texture gives A = 1 itself). Set
		// one channel at a time: GL_TEXTURE_SWIZZLE_RGBA is not in OpenGL ES 3.0, the four single ones are, as in
		// OpenGL 3.3 and later.
		void setSwizzle(PixelLayout layout){
			bool gray = layout == PixelLayout::Gray8;
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_RED);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_G, gray ? GL_RED : GL_GREEN);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, gray ? GL_RED : GL_BLUE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, gray ? GL_ONE : GL_ALPHA);
		}

		// Sized formats, valid with GL_UNSIGNED_BYTE in OpenGL 4.1 and in OpenGL ES 3.0
		GLenum internalFormatOf(PixelLayout layout){
			switch(layout){
				case PixelLayout::Gray8:  return GL_R8;
				case PixelLayout::RGB24:  return GL_RGB8;
				case PixelLayout::RGBA32: return GL_RGBA8;
			}
			return GL_RGBA8;
		}

		GLenum formatOf(PixelLayout layout){
			switch(layout){
				case PixelLayout::Gray8:  return GL_RED;
				case PixelLayout::RGB24:  return GL_RGB;
				case PixelLayout::RGBA32: return GL_RGBA;
			}
			return GL_RGBA;
		}

		int64_t roundUp(int64_t bytes, int alignment){ return (bytes + alignment - 1) / alignment * alignment; }

		std::string formatted(const char* format, long long a, long long b = 0, long long c = 0, long long d = 0){
			char text[200];
			std::snprintf(text, sizeof(text), format, a, b, c, d);
			return text;
		}

	}


	int bytesPerPixel(PixelLayout layout){
		switch(layout){
			case PixelLayout::Gray8:  return 1;
			case PixelLayout::RGB24:  return 3;
			case PixelLayout::RGBA32: return 4;
		}
		return 0;
	}


	namespace Detail {

		UnpackPlan planUnpack(int width, int height, int stride, PixelLayout layout){
			UnpackPlan plan;
			const int pixelBytes = bytesPerPixel(layout);
			if(pixelBytes == 0){
				plan.refusal = formatted("an unknown pixel layout (%lld)", (long long)layout);
				return plan;
			}
			if(width <= 0 || height <= 0){
				plan.refusal = formatted("a size of %lld x %lld pixels", width, height);
				return plan;
			}
			const int64_t rowBytes = (int64_t)width * pixelBytes;
			if(rowBytes > INT32_MAX){
				plan.refusal = formatted("a row of %lld bytes, beyond 2^31", rowBytes);
				return plan;
			}
			if(stride < rowBytes){
				plan.refusal = formatted("a stride of %lld bytes cannot hold a row of %lld bytes (%lld pixels times %lld)",
				                         stride, rowBytes, width, pixelBytes);
				return plan;
			}
			const int64_t pictureBytes = (int64_t)stride * (height - 1) + rowBytes;
			if(pictureBytes > INT32_MAX){
				plan.refusal = formatted("a picture of %lld bytes, beyond 2^31", pictureBytes);
				return plan;
			}
			plan.rowBytes = (int)rowBytes;

			// the width as the row length: OpenGL rounds a row up to the alignment
			const int alignments[] = {8, 4, 2, 1};
			for(int alignment : alignments){
				if(roundUp(rowBytes, alignment) == stride){
					plan.alignment = alignment;
					return plan;
				}
			}

			// a longer row length whose rounded row is the stride: n * pixelBytes within (stride - alignment, stride]
			for(int alignment : alignments){
				for(int64_t rowLength = stride / pixelBytes; rowLength > width && rowLength * pixelBytes > stride - alignment; rowLength--){
					if(roundUp(rowLength * pixelBytes, alignment) == stride){
						plan.alignment = alignment;
						plan.rowLength = (int)rowLength;
						return plan;
					}
				}
			}

			// neither: the rows are copied together, tightly packed
			plan.packRows = true;
			return plan;
		}

		int freeAllTextures(){
			int count = (int)g_madeTextures.size();
			for(const MadeTexture& made : g_madeTextures){
				GLuint textureID = made.id;
				glDeleteTextures(1, &textureID);
			}
			g_madeTextures.clear();
			return count;
		}

	}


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
		setFilteringAndEdges();

		// Upload pixels into texture
	#if defined(GL_UNPACK_ROW_LENGTH) && !defined(__EMSCRIPTEN__)
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	#endif
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, image_data);
		stbi_image_free(image_data);

		const MadeTexture& made = addMade(textureID, width, height, PixelLayout::RGBA32);
		out.width = width;
		out.height = height;
		out.id = textureID;
		out.layout = PixelLayout::RGBA32;
		out.serial = made.serial;
		return true;
	}


	bool updateTexture(Texture& texture, const void* pixels, int width, int height, int stride, PixelLayout layout){

		// the arguments first, so that each refusal is told apart from "no context"
		if(pixels == nullptr){
			Detail::log(LogLevel::Error, "Texture not updated: no pixels (a null pointer)");
			return false;
		}
		const Detail::UnpackPlan plan = Detail::planUnpack(width, height, stride, layout);
		if(!plan.refusal.empty()){
			Detail::log(LogLevel::Error, "Texture not updated: %s", plan.refusal.c_str());
			return false;
		}
		if(glfwGetCurrentContext() == nullptr){
			Detail::log(LogLevel::Error, "Texture not updated: no OpenGL context (call it while Lampe::run() runs)");
			return false;
		}
		GLint maxSize = 0;
		glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
		if(width > maxSize || height > maxSize){
			Detail::log(LogLevel::Error, "Texture not updated: %d x %d pixels, OpenGL allows %d at most", width, height, maxSize);
			return false;
		}

		// rows OpenGL cannot step over with its unpack state: copied together (kept between calls, main thread only)
		const unsigned char* source = (const unsigned char*)pixels;
		static std::vector<unsigned char> packed;
		if(plan.packRows){
			packed.resize((size_t)plan.rowBytes * (size_t)height);
			for(int row = 0; row < height; row++){
				std::memcpy(packed.data() + (size_t)row * plan.rowBytes, source + (size_t)row * stride, plan.rowBytes);
			}
			source = packed.data();
		}

		// OpenGL's state this changes, put back at the end: ImGui's uploads and loadTexture() rely on the defaults
		GLint lastTexture = 0, lastAlignment = 4, lastRowLength = 0, lastUnpackBuffer = 0;
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &lastTexture);
		glGetIntegerv(GL_UNPACK_ALIGNMENT, &lastAlignment);
		glGetIntegerv(GL_UNPACK_ROW_LENGTH, &lastRowLength);
		glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &lastUnpackBuffer);
		if(lastUnpackBuffer != 0) glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);   // else the pointer would be read as an offset
		glPixelStorei(GL_UNPACK_ALIGNMENT, plan.packRows ? 1 : plan.alignment);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, plan.packRows ? 0 : plan.rowLength);

		MadeTexture* made = findMade(texture);
		if(made != nullptr && made->width == width && made->height == height && made->layout == layout){
			// the same size and layout: in place
			glBindTexture(GL_TEXTURE_2D, made->id);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, formatOf(layout), GL_UNSIGNED_BYTE, source);
		}
		else{
			// none yet, or a new size or layout: new storage, under the same id when there was one
			if(made == nullptr){
				GLuint textureID = 0;
				glGenTextures(1, &textureID);
				made = &addMade(textureID, width, height, layout);
				glBindTexture(GL_TEXTURE_2D, made->id);
				setFilteringAndEdges();
			}
			else glBindTexture(GL_TEXTURE_2D, made->id);
			setSwizzle(layout);
			glTexImage2D(GL_TEXTURE_2D, 0, (GLint)internalFormatOf(layout), width, height, 0, formatOf(layout), GL_UNSIGNED_BYTE, source);
			made->width = width;
			made->height = height;
			made->layout = layout;
		}

		glPixelStorei(GL_UNPACK_ROW_LENGTH, lastRowLength);
		glPixelStorei(GL_UNPACK_ALIGNMENT, lastAlignment);
		if(lastUnpackBuffer != 0) glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)lastUnpackBuffer);
		glBindTexture(GL_TEXTURE_2D, (GLuint)lastTexture);

		texture.width = width;
		texture.height = height;
		texture.id = made->id;
		texture.layout = layout;
		texture.serial = made->serial;
		return true;
	}


	void freeTexture(Texture& texture){
		for(size_t i = 0; i < g_madeTextures.size(); i++){
			const MadeTexture& made = g_madeTextures[i];
			if(made.id != texture.id || made.serial != texture.serial || texture.id == 0) continue;
			// without a context (not while run() runs) it stays known, and run() frees it at its end
			if(glfwGetCurrentContext() == nullptr) break;
			GLuint textureID = made.id;
			glDeleteTextures(1, &textureID);
			g_madeTextures.erase(g_madeTextures.begin() + (long)i);
			break;
		}
		texture = Texture{};
	}

}
