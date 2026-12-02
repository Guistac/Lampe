// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// loadFont() and ImGui's own font as the fallback. Written for Lampe; the oversampling (4 x 4) and the scaling of
// every size by the GUI scale are those of Stacato's src/Gui/Assets/Fonts.cpp, whose named slots stay in Stacato.

#include <Lampe/Font.hpp>
#include <Lampe/App.hpp>

#include "Gui_Private.hpp"
#include "Log_Private.hpp"

#include <filesystem>
#include <system_error>

namespace Lampe {

	ImFont* loadFont(const char* path, float size){
		if(!Detail::isStarting()){
			Detail::log(LogLevel::Error, "Font %s not loaded: loadFont() is called in onStart only", path ? path : "(null)");
			return nullptr;
		}
		std::error_code ec;
		if(path == nullptr || !std::filesystem::is_regular_file(path, ec)){
			Detail::log(LogLevel::Error, "Font %s not loaded: no such file", path ? path : "(null)");
			return nullptr;
		}
		if(size <= 0.0f){
			Detail::log(LogLevel::Error, "Font %s not loaded: size %.1f", path, size);
			return nullptr;
		}
		ImFontConfig conf;
		conf.OversampleH = 4;
		conf.OversampleV = 4;
		ImFont* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(path, size * scale(), &conf);
		if(font == nullptr) Detail::log(LogLevel::Error, "Font %s not loaded by ImGui", path);
		return font;
	}

	namespace Detail {

		void loadDefaultFontIfNone(){
			ImFontAtlas* atlas = ImGui::GetIO().Fonts;
			if(atlas->Fonts.Size > 0) return;
			ImFontConfig conf;
			conf.SizePixels = 13.0f * scale();
			atlas->AddFontDefault(&conf);
		}

	}

}
