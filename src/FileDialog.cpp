// SPDX-License-Identifier: MIT
// Copyright (c) 2021-2026 L'Atelier Artefact & Leo Becker
// adapted for Lampe by Leo Becker, 2026
//
// Ported from Stacato's src/Gui/Utilities/FileDialog.cpp. What changed (see the header): init() and terminate() left;
// FilePath::set() and FileTypeFilter's constructor moved here from the header, with bounded copies; Lampe's log in
// place of the Logger; a picked path that does not fit in FilePath makes the call return false (a multiple pick then
// leaves paths empty); the filter arrays are held in a std::vector in place of new[] and delete[].

#include <Lampe/FileDialog.hpp>

#include "Log_Private.hpp"

#include <nfd.hpp>

#include <cstdio>
#include <cstring>

namespace Lampe::FileDialog {

	bool FilePath::set(const char* fp) {
		path[0] = 0;
		file = nullptr;
		extension = nullptr;
		if (fp == nullptr) return false;
		size_t l = strlen(fp);
		if (l >= sizeof(path)) {
			Detail::log(LogLevel::Error, "File path of %zu bytes does not fit in %zu: %.64s...", l, sizeof(path) - 1, fp);
			return false;
		}
		memcpy(path, fp, l + 1);
		for (int i = int(l) - 1; i >= 0; i--) {
			if (path[i] == '/' || path[i] == '\\') {
				file = &path[i + 1];
				break;
			}
		}
		for (int i = int(l) - 1; i >= 0; i--) {
			if (path[i] == '.') {
				extension = &path[i + 1];
				break;
			}
		}
		return true;
	}

	FileTypeFilter::FileTypeFilter(const char* type, const char* extensions) {
		if (type == nullptr) type = "";
		if (extensions == nullptr) extensions = "";
		if (strlen(type) >= sizeof(fileTypeString) || strlen(extensions) >= sizeof(extensionsString))
			Detail::log(LogLevel::Warning, "File type filter cut to %zu bytes: %s (%s)", sizeof(fileTypeString) - 1, type, extensions);
		snprintf(fileTypeString, sizeof(fileTypeString), "%s", type);
		snprintf(extensionsString, sizeof(extensionsString), "%s", extensions);
	}

    bool load(FilePath& filePath) {
        std::vector<FileTypeFilter> dummy;
        return load(filePath, dummy);
    }

    bool load(FilePath& filePath, FileTypeFilter& filter) {
        std::vector<FileTypeFilter> filters;
        filters.push_back(filter);
        return load(filePath, filters);
    }

	bool load(FilePath& filePath, std::vector<FileTypeFilter>& fileTypeFilters) {
        NFD::UniquePath outPath;
        std::vector<nfdfilteritem_t> filters(fileTypeFilters.size());
        for (size_t i = 0; i < fileTypeFilters.size(); i++) {
            filters[i].name = fileTypeFilters[i].fileTypeString;
            filters[i].spec = fileTypeFilters[i].extensionsString;
        }
        nfdresult_t result = NFD::OpenDialog(outPath, filters.data(), (nfdfiltersize_t)filters.size());
        if (result == NFD_OKAY) return filePath.set(outPath.get());
        else if (result == NFD_CANCEL) return false;
        else Detail::log(LogLevel::Error, "Load file dialog: %s", NFD::GetError());
        return false;
	}

    bool loadMultiple(std::vector<FilePath>& paths) {
        std::vector<FileTypeFilter> dummy;
        return loadMultiple(paths, dummy);
    }
    
    bool loadMultiple(std::vector<FilePath>& paths, FileTypeFilter& filter) {
        std::vector<FileTypeFilter> filters;
        filters.push_back(filter);
        return loadMultiple(paths, filters);
    }

    bool loadMultiple(std::vector<FilePath>& paths, std::vector<FileTypeFilter>& fileTypeFilters) {
        NFD::UniquePathSet outPaths;
        std::vector<nfdfilteritem_t> filters(fileTypeFilters.size());
        for (size_t i = 0; i < fileTypeFilters.size(); i++) {
            filters[i].name = fileTypeFilters[i].fileTypeString;
            filters[i].spec = fileTypeFilters[i].extensionsString;
        }
        nfdresult_t result = NFD::OpenDialogMultiple(outPaths, filters.data(), (nfdfiltersize_t)filters.size());
        if (result == NFD_OKAY) {
            nfdpathsetsize_t numPaths;
            NFD::PathSet::Count(outPaths, numPaths);
            paths.resize(numPaths);
            for (nfdpathsetsize_t i = 0; i < numPaths; ++i) {
                NFD::UniquePathSetPath path;
                NFD::PathSet::GetPath(outPaths, i, path);
                if (!paths[i].set(path.get())) {
                    paths.clear();
                    return false;
                }
            }
            return true;
        }
        else if (result == NFD_CANCEL) return false;
        else Detail::log(LogLevel::Error, "Load multiple files dialog: %s", NFD::GetError());
        return false;
    }

    bool save(FilePath& path, const char* defaultName) {
        std::vector<FileTypeFilter> dummy;
        return save(path, dummy, defaultName);
    }
    
    bool save(FilePath& path, FileTypeFilter& filter, const char* defaultName) {
        std::vector<FileTypeFilter> filters;
        filters.push_back(filter);
        return save(path, filters, defaultName);
    }

    bool save(FilePath& path, std::vector<FileTypeFilter>& fileTypeFilters, const char* defaultName) {
        NFD::UniquePath savePath;
        std::vector<nfdfilteritem_t> filters(fileTypeFilters.size());
        for (size_t i = 0; i < fileTypeFilters.size(); i++) {
            filters[i].name = fileTypeFilters[i].fileTypeString;
            filters[i].spec = fileTypeFilters[i].extensionsString;
        }
        nfdresult_t result = NFD::SaveDialog(savePath, filters.data(), (nfdfiltersize_t)filters.size(), NULL, defaultName);
        if (result == NFD_OKAY) return path.set(savePath.get());
        else if (result == NFD_CANCEL) return false;
        else Detail::log(LogLevel::Error, "Save file dialog: %s", NFD::GetError());
        return false;
    }
    
    bool openFolder(FilePath& path) {
        NFD::UniquePath outPath;
        nfdresult_t result = NFD::PickFolder(outPath);
        if (result == NFD_OKAY) return path.set(outPath.get());
        else if (result == NFD_CANCEL) return false;
        else Detail::log(LogLevel::Error, "Folder dialog: %s", NFD::GetError());
        return false;
    }

}
