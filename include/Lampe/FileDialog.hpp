// SPDX-License-Identifier: MIT
// Copyright (c) 2021-2026 L'Atelier Artefact & Leo Becker
// adapted for Lampe by Leo Becker, 2026
//
// The system's file dialogs (nativefiledialog-extended). Ported from Stacato's src/Gui/Utilities/FileDialog.h. What
// changed: in namespace Lampe::FileDialog; init() and terminate() left, since Lampe::run() initializes the dialogs
// and closes them; the copies into the fixed buffers are bounded: FilePath::set() refuses a path that does not fit
// (it returns false and leaves the path empty) and FileTypeFilter cuts a text that does not fit, each with a log
// message; errors go to Lampe's log function in place of Stacato's Logger.
//
// Main thread, while Lampe::run() runs. Each call blocks until the dialog closes; false: cancelled or failed.

#pragma once

#include <vector>

namespace Lampe::FileDialog {

	struct FilePath {
		// Copies fp into path and points file and extension into it; false (path empty) when fp is longer than 511
		// bytes. file: after the last '/' or '\\', nullptr when there is none; extension: after the last '.',
		// nullptr when there is none. Both point into this object: a copy of it points into the original.
		bool set(const char* fp);
		char path[512] = { 0 };
		const char* file = nullptr;
		const char* extension = nullptr;
	};

	struct FileTypeFilter {
		// type: the name shown ("Images"); extensions: comma-separated without dots ("png,jpg"). Each is cut to 127
		// bytes.
		FileTypeFilter(const char* type, const char* extensions);
		char fileTypeString[128];
		char extensionsString[128];
	};


	bool load(FilePath& path);
	bool load(FilePath& path, std::vector<FileTypeFilter>& fileTypeFilters);
	bool load(FilePath& path, FileTypeFilter& fileTypeFilter);
	bool loadMultiple(std::vector<FilePath>& paths);
	bool loadMultiple(std::vector<FilePath>& paths, std::vector<FileTypeFilter>& fileTypeFilter);
	bool loadMultiple(std::vector<FilePath>& paths, FileTypeFilter& fileTypeFilter);
	bool save(FilePath& path, const char* defaultName = nullptr);
	bool save(FilePath& path, std::vector<FileTypeFilter>& fileTypeFiler, const char* defaultName = nullptr);
	bool save(FilePath& path, FileTypeFilter& fileTypeFilter, const char* defaultName = nullptr);
	bool openFolder(FilePath& path);

}
