// This is part of MediaTok Desktop.
#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>

namespace MediaTok {

bool RunHiddenProcess(
	const QString &executable,
	const QStringList &arguments,
	const QString &workingDirectory,
	int timeoutMs,
	int *exitCode = nullptr);

bool StartDetachedHiddenProcess(
	const QString &executable,
	const QStringList &arguments,
	const QString &workingDirectory);

} // namespace MediaTok
