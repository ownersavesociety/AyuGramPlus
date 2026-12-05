// This is part of MediaTok Desktop — Checkmarks, Section Icons, Auto-Delete & Shadow Ignore Studios.
// This is part of MediaTok Desktop.
#include "ayu/features/mediatok/mediatok_features.h"

#include "apiwrap.h"
#include "api/api_sending.h"
#include "ayu/ayu_settings.h"
#include "ayu/features/mediatok/mediatok_fonts.h"
#include "ayu/features/mediatok/mediatok_langs.h"
#include "ayu/features/mediatok/mediatok_process.h"
#include "ayu/features/mediatok/mediatok_voicemod.h"
#include "ayu/features/mediatok/mediatok_waves.h"
#include "ayu/features/mediatok/mediatok_win_build.h"
#include "ayu/utils/telegram_helpers.h"
#include "base/call_delayed.h"
#include "base/random.h"
#include "base/unixtime.h"
#include "base/weak_ptr.h"
#include "core/application.h"
#include "core/file_utilities.h"
#include "data/data_changes.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_emoji_statuses.h"
#include "data/data_file_origin.h"
#include "data/data_folder.h"
#include "data/data_histories.h"
#include "data/data_media_types.h"
#include "data/data_peer.h"
#include "data/data_photo.h"
#include "data/data_photo_media.h"
#include "data/data_search_controller.h"
#include "data/data_session.h"
#include "data/data_types.h"
#include "data/data_user.h"
#include "data/data_web_page.h"
#include "data/stickers/data_custom_emoji.h"
#include "data/stickers/data_stickers.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_main_list.h"
#include "dialogs/dialogs_row.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "history/view/history_view_element.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "media/media_video_frames.h"
#include "storage/localimageloader.h"
#include "storage/storage_media_prepare.h"
#include "styles/style_boxes.h"
#include "styles/style_info.h"
#include "styles/style_layers.h"
#include "styles/style_passcode_box.h"
#include "styles/style_settings.h"
#include "ui/boxes/confirm_box.h"
#include "ui/chat/attach/attach_prepare.h"
#include "ui/image/image.h"
#include "ui/image/image_location_factory.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "ui/text/text_utilities.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_adaptive.h"
#include "window/window_session_controller.h"

#include <QtCore/QBuffer>
#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QSet>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QFont>
#include <QtGui/QGuiApplication>
#include <QtGui/QImageReader>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QHostInfo>
#include <QtNetwork/QHttpMultiPart>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>


namespace MediaTok {
namespace {

[[nodiscard]] QString RealMainUsername(not_null<const PeerData*> peer) {
	if (const auto user = peer->asUser()) {
		return user->username();
	} else if (const auto channel = peer->asChannel()) {
		return channel->username();
	}
	return QString();
}

} // namespace

namespace {

bool WriteJsonAtomic(const QString &path, const QJsonObject &obj) {
	QDir().mkpath(QFileInfo(path).absolutePath());
	QSaveFile sf(path);
	if (!sf.open(QIODevice::WriteOnly)) {
		return false;
	}
	const auto data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
	if (sf.write(data) != data.size()) {
		sf.cancelWriting();
		return false;
	}
	return sf.commit();
}

QJsonObject ReadJsonObject(const QString &path) {
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return {};
	}
	const auto doc = QJsonDocument::fromJson(f.readAll());
	return doc.isObject() ? doc.object() : QJsonObject();
}

bool SaveNormalizedPngAtomic(
		const QString &srcPath,
		const QString &dstPath,
		int targetSide,
		bool centerCrop,
		QString *errorOut = nullptr) {
	QImageReader reader(srcPath);
	reader.setAutoTransform(true);
	QImage src = reader.read();
	if (src.isNull() || src.width() <= 0 || src.height() <= 0) {
		if (errorOut) {
			*errorOut = u"Не удалось прочитать изображение (проверьте PNG/JPG)"_q;
		}
		return false;
	}

	QImage canvas(targetSide, targetSide, QImage::Format_ARGB32_Premultiplied);
	canvas.fill(Qt::transparent);
	{
		QPainter p(&canvas);
		p.setRenderHints(
			QPainter::Antialiasing | QPainter::SmoothPixmapTransform,
			true);
		const double sw = double(src.width());
		const double sh = double(src.height());
		if (centerCrop) {
			const double side = std::min(sw, sh);
			const QRectF srcRect(
				(sw - side) * 0.5,
				(sh - side) * 0.5,
				side,
				side);
			p.drawImage(
				QRectF(0.0, 0.0, double(targetSide), double(targetSide)),
				src,
				srcRect);
		} else {
			const double scale = std::min(double(targetSide) / sw, double(targetSide) / sh);
			const double dw = sw * scale;
			const double dh = sh * scale;
			p.drawImage(
				QRectF(
					(double(targetSide) - dw) * 0.5,
					(double(targetSide) - dh) * 0.5,
					dw,
					dh),
				src);
		}
	}

	QDir().mkpath(QFileInfo(dstPath).absolutePath());
	QSaveFile sf(dstPath);
	if (!sf.open(QIODevice::WriteOnly)) {
		if (errorOut) {
			*errorOut = u"Не удалось открыть файл для записи PNG"_q;
		}
		return false;
	}
	if (!canvas.save(&sf, "PNG") || !sf.commit()) {
		sf.cancelWriting();
		if (errorOut) {
			*errorOut = u"Не удалось сохранить PNG на диск"_q;
		}
		return false;
	}
	return true;
}

void RepaintAllTopLevelWidgets() {
	for (auto *widget : QApplication::topLevelWidgets()) {
		if (widget && widget->isVisible()) {
			widget->update();
			for (auto *child : widget->findChildren<QWidget*>()) {
				if (child && child->isVisible()) {
					child->update();
				}
			}
		}
	}
}

[[nodiscard]] QString CheckmarksDirPath() {
	return cWorkingDir() + u"tdata/MediaTok_Avatars/checkmarks"_q;
}

[[nodiscard]] QString CheckmarksConfigPath() {
	return CheckmarksDirPath() + u"/config.json"_q;
}

[[nodiscard]] QString CheckmarkPngPath(bool isRead) {
	return CheckmarksDirPath() + (isRead ? u"/read.png"_q : u"/delivered.png"_q);
}

struct CheckmarkCacheState {
	bool loaded = false;
	int mode = 0; // 0 = default, 1 = minimal dot, 2 = custom_png, 3 = emoji
	QImage deliveredImg;
	QImage readImg;
	QString deliveredEmoji = u"✓"_q;
	QString readEmoji = u"🔥"_q;
};

CheckmarkCacheState &CheckmarksCache() {
	static CheckmarkCacheState state;
	return state;
}

void ReloadCheckmarksCache() {
	auto &s = CheckmarksCache();
	s.loaded = true;
	const auto obj = ReadJsonObject(CheckmarksConfigPath());
	const auto modeStr = obj.value(u"mode"_q).toString(u"default"_q);
	if (modeStr == u"minimal"_q) {
		s.mode = 1;
	} else if (modeStr == u"custom_png"_q) {
		s.mode = 2;
	} else if (modeStr == u"emoji"_q) {
		s.mode = 3;
	} else {
		s.mode = 0;
	}
	const auto dEmoji = obj.value(u"delivered_emoji"_q).toString().trimmed();
	const auto rEmoji = obj.value(u"read_emoji"_q).toString().trimmed();
	s.deliveredEmoji = dEmoji.isEmpty() ? u"✓"_q : dEmoji;
	s.readEmoji = rEmoji.isEmpty() ? u"🔥"_q : rEmoji;
	auto loadImg = [](const QString &path) -> QImage {
		if (!QFileInfo::exists(path)) {
			return {};
		}
		QImage img(path);
		return img.isNull()
			? QImage()
			: img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	};
	s.deliveredImg = loadImg(CheckmarkPngPath(false));
	s.readImg = loadImg(CheckmarkPngPath(true));
}

void EnsureCheckmarksLoaded() {
	if (!CheckmarksCache().loaded) {
		ReloadCheckmarksCache();
	}
}

void SaveCheckmarksConfig(int mode, const QString &deliveredEmoji, const QString &readEmoji) {
	EnsureCheckmarksLoaded();
	const int clamped = std::clamp(mode, 0, 3);
	auto &s = CheckmarksCache();
	s.mode = clamped;
	auto safeTruncate = [](const QString &raw, int maxUnits) -> QString {
		QString s = raw.trimmed();
		if (s.size() <= maxUnits) {
			return s;
		}
		int cut = maxUnits;
		if (cut > 0 && s.at(cut - 1).isHighSurrogate()) {
			--cut;
		}
		return s.left(cut);
	};
	if (!deliveredEmoji.trimmed().isEmpty()) {
		s.deliveredEmoji = safeTruncate(deliveredEmoji, 8);
	}
	if (!readEmoji.trimmed().isEmpty()) {
		s.readEmoji = safeTruncate(readEmoji, 8);
	}
	QJsonObject obj;
	obj.insert(
		u"mode"_q,
		clamped == 1 ? u"minimal"_q
		: clamped == 2 ? u"custom_png"_q
		: clamped == 3 ? u"emoji"_q
		: u"default"_q);
	obj.insert(u"delivered_emoji"_q, s.deliveredEmoji);
	obj.insert(u"read_emoji"_q, s.readEmoji);
	WriteJsonAtomic(CheckmarksConfigPath(), obj);
	RepaintAllTopLevelWidgets();
}

void SaveCheckmarksMode(int mode) {
	EnsureCheckmarksLoaded();
	const auto &s = CheckmarksCache();
	SaveCheckmarksConfig(mode, s.deliveredEmoji, s.readEmoji);
}

void DrawClassicCheckmarkPreview(
		QPainter &p,
		const QRect &rect,
		bool isRead,
		const QColor &color) {
	p.save();
	p.setRenderHint(QPainter::Antialiasing, true);
	QPen pen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
	p.setPen(pen);
	const double cx = rect.center().x();
	const double cy = rect.center().y();
	auto drawOne = [&](double dx) {
		QPainterPath path;
		path.moveTo(cx + dx - 4.5, cy + 0.5);
		path.lineTo(cx + dx - 1.5, cy + 3.5);
		path.lineTo(cx + dx + 4.5, cy - 3.5);
		p.drawPath(path);
	};
	if (isRead) {
		drawOne(-2.5);
		drawOne(2.5);
	} else {
		drawOne(0.0);
	}
	p.restore();
}

[[nodiscard]] QString SectionIconsDirPath() {
	return cWorkingDir() + u"tdata/MediaTok_Avatars/section_icons"_q;
}

[[nodiscard]] QString SectionIconsConfigPath() {
	return SectionIconsDirPath() + u"/config.json"_q;
}

struct SectionIconEntry {
	QString key;
	QString title;
};

const std::vector<SectionIconEntry> &SectionIconCatalog() {
	static const std::vector<SectionIconEntry> kCatalog = {
		{ u"section/mediatok"_q, u"MediaTok: AI, Видео, Войсмод"_q },
		{ u"section/ghost"_q, u"Режим призрака и скрытность"_q },
		{ u"section/filters"_q, u"Фильтры"_q },
		{ u"section/general"_q, u"Общие настройки"_q },
		{ u"section/appearance"_q, u"Внешний вид"_q },
		{ u"section/chats"_q, u"Чаты"_q },
		{ u"section/other"_q, u"Прочее"_q },
		{ u"mediatok/updateCenter"_q, u"Обновление"_q },
		{ u"mediatok/tonkeeperWallet"_q, u"Tonkeeper"_q },
		{ u"mediatok/checkmarks"_q, u"Галочки прочтения"_q },
		{ u"mediatok/sectionIcons"_q, u"Иконки разделов"_q },
		{ u"mediatok/autoDelete"_q, u"Таймеры автоудаления"_q },
		{ u"mediatok/shadowIgnore"_q, u"Теневой игнор"_q },
		{ u"mediatok/fontsStudio"_q, u"Студия шрифтов"_q },
		{ u"mediatok/antiCasinoKeywords"_q, u"Анти-Казино и Фильтр слов"_q },
		{ u"mediatok/builtInProxies"_q, u"Встроенные прокси"_q },
		{ u"mediatok/geminiApiKey"_q, u"Gemini API"_q },
		{ u"mediatok/voicemodPreset"_q, u"Voicemod"_q },
	};
	return kCatalog;
}

struct SectionIconsCacheState {
	bool loaded = false;
	std::map<QString, QString> keyToFile;
	std::map<QString, QImage> fileToImage;
};

SectionIconsCacheState &SectionIconsCache() {
	static SectionIconsCacheState state;
	return state;
}

rpl::event_stream<> &SectionIconsChangedStream() {
	static rpl::event_stream<> stream;
	return stream;
}

void EnsureSectionIconsLoaded() {
	auto &s = SectionIconsCache();
	if (s.loaded) {
		return;
	}
	s.loaded = true;
	s.keyToFile.clear();
	s.fileToImage.clear();
	const auto obj = ReadJsonObject(SectionIconsConfigPath());
	const auto iconsObj = obj.value(u"icons"_q).toObject();
	const auto dir = SectionIconsDirPath();
	for (auto it = iconsObj.begin(); it != iconsObj.end(); ++it) {
		const auto fileName = it.value().toString().trimmed();
		if (fileName.isEmpty() || fileName.contains('/') || fileName.contains('\\')) {
			continue;
		}
		const auto fullPath = dir + u"/"_q + fileName;
		if (!QFileInfo::exists(fullPath)) {
			continue;
		}
		s.keyToFile[it.key()] = fileName;
		if (s.fileToImage.find(fileName) == s.fileToImage.end()) {
			QImage img(fullPath);
			if (!img.isNull()) {
				s.fileToImage[fileName] = img.convertToFormat(
					QImage::Format_ARGB32_Premultiplied);
			}
		}
	}
}

void SaveSectionIconsConfig() {
	EnsureSectionIconsLoaded();
	QJsonObject iconsObj;
	for (const auto &[key, fileName] : SectionIconsCache().keyToFile) {
		iconsObj.insert(key, fileName);
	}
	QJsonObject root;
	root.insert(u"icons"_q, iconsObj);
	WriteJsonAtomic(SectionIconsConfigPath(), root);
}

QImage CachedSectionIconImage(const QString &sectionKey) {
	EnsureSectionIconsLoaded();
	const auto &s = SectionIconsCache();
	const auto it = s.keyToFile.find(sectionKey);
	if (it == s.keyToFile.end()) {
		return {};
	}
	const auto imgIt = s.fileToImage.find(it->second);
	return (imgIt != s.fileToImage.end()) ? imgIt->second : QImage();
}

bool HasCustomSectionIcon(const QString &sectionKey) {
	return !CachedSectionIconImage(sectionKey).isNull();
}

QString SafeSectionIconFileName(const QString &sectionKey) {
	QString clean = sectionKey;
	clean.replace('/', '_');
	clean.replace('\\', '_');
	clean.replace(':', '_');
	clean.replace(' ', '_');
	return clean + u".png"_q;
}

bool SetCustomSectionIconFromFile(
		const QString &sectionKey,
		const QString &srcPath,
		QString *errorOut = nullptr) {
	EnsureSectionIconsLoaded();
	const auto fileName = SafeSectionIconFileName(sectionKey);
	const auto dstPath = SectionIconsDirPath() + u"/"_q + fileName;
	if (!SaveNormalizedPngAtomic(srcPath, dstPath, 128, true, errorOut)) {
		return false;
	}
	QImage loaded(dstPath);
	if (loaded.isNull()) {
		return false;
	}
	auto &s = SectionIconsCache();
	s.keyToFile[sectionKey] = fileName;
	s.fileToImage[fileName] = loaded.convertToFormat(
		QImage::Format_ARGB32_Premultiplied);
	SaveSectionIconsConfig();
	SectionIconsChangedStream().fire({});
	RepaintAllTopLevelWidgets();
	return true;
}

bool SetAllSectionIconsFromFile(
		const QString &srcPath,
		QString *errorOut = nullptr) {
	EnsureSectionIconsLoaded();
	const auto fileName = u"all_sections.png"_q;
	const auto dstPath = SectionIconsDirPath() + u"/"_q + fileName;
	if (!SaveNormalizedPngAtomic(srcPath, dstPath, 128, true, errorOut)) {
		return false;
	}
	QImage loaded(dstPath);
	if (loaded.isNull()) {
		return false;
	}
	auto &s = SectionIconsCache();
	s.fileToImage[fileName] = loaded.convertToFormat(
		QImage::Format_ARGB32_Premultiplied);
	for (const auto &entry : SectionIconCatalog()) {
		s.keyToFile[entry.key] = fileName;
	}
	SaveSectionIconsConfig();
	SectionIconsChangedStream().fire({});
	RepaintAllTopLevelWidgets();
	return true;
}

void ResetSingleSectionIcon(const QString &sectionKey) {
	EnsureSectionIconsLoaded();
	auto &s = SectionIconsCache();
	const auto it = s.keyToFile.find(sectionKey);
	if (it == s.keyToFile.end()) {
		return;
	}
	const auto oldFile = it->second;
	s.keyToFile.erase(it);
	bool stillUsed = false;
	for (const auto &[k, f] : s.keyToFile) {
		if (f == oldFile) {
			stillUsed = true;
			break;
		}
	}
	if (!stillUsed) {
		s.fileToImage.erase(oldFile);
		QFile::remove(SectionIconsDirPath() + u"/"_q + oldFile);
	}
	SaveSectionIconsConfig();
	SectionIconsChangedStream().fire({});
	RepaintAllTopLevelWidgets();
}

void ResetAllSectionIcons() {
	EnsureSectionIconsLoaded();
	auto &s = SectionIconsCache();
	s.keyToFile.clear();
	s.fileToImage.clear();
	QDir dir(SectionIconsDirPath());
	if (dir.exists()) {
		for (const auto &fi : dir.entryInfoList(QStringList{ u"*.png"_q }, QDir::Files)) {
			QFile::remove(fi.absoluteFilePath());
		}
	}
	SaveSectionIconsConfig();
	SectionIconsChangedStream().fire({});
	RepaintAllTopLevelWidgets();
}

[[nodiscard]] QString AutoDelMsConfigPath() {
	return cWorkingDir() + u"tdata/MediaTok_Avatars/autodel_ms.json"_q;
}

struct AutoDelMsCacheState {
	bool loaded = false;
	std::map<int64, int64> peerMs;
};

AutoDelMsCacheState &AutoDelMsCache() {
	static AutoDelMsCacheState state;
	return state;
}

void EnsureAutoDelMsLoaded() {
	auto &s = AutoDelMsCache();
	if (s.loaded) {
		return;
	}
	s.loaded = true;
	s.peerMs.clear();
	const auto obj = ReadJsonObject(AutoDelMsConfigPath());
	const auto mapObj = obj.value(u"peers"_q).toObject();
	for (auto it = mapObj.begin(); it != mapObj.end(); ++it) {
		bool ok = false;
		const int64 id = it.key().toLongLong(&ok);
		const int64 ms = static_cast<int64>(it.value().toDouble(0.0));
		if (ok && id != 0 && ms > 0) {
			s.peerMs[id] = std::clamp<int64>(ms, 50, 604800000);
		}
	}
}

void SaveAutoDelMsConfig() {
	EnsureAutoDelMsLoaded();
	QJsonObject peersObj;
	for (const auto &[id, ms] : AutoDelMsCache().peerMs) {
		if (ms > 0) {
			peersObj.insert(QString::number(id), double(ms));
		}
	}
	QJsonObject root;
	root.insert(u"peers"_q, peersObj);
	WriteJsonAtomic(AutoDelMsConfigPath(), root);
}

QString FormatPeerDisplayName(int64 dialogId) {
	if (PeerData *peer = getPeerFromDialogId(dialogId)) {
		const auto name = peer->name().trimmed();
		const auto user = RealMainUsername(peer).trimmed();
		if (!name.isEmpty() && !user.isEmpty()) {
			return u"%1 (@%2) • %3"_q.arg(name, user).arg(dialogId);
		}
		if (!name.isEmpty()) {
			return u"%1 • %2"_q.arg(name).arg(dialogId);
		}
	}
	return u"ID %1"_q.arg(dialogId);
}

[[nodiscard]] QString VisualEmojiStatusConfigPath() {
	return cWorkingDir() + u"tdata/MediaTok_Avatars/visual_emoji_status.json"_q;
}

struct VisualEmojiStatusCacheState {
	bool loaded = false;
	std::unordered_map<int64, DocumentId> peerEmoji;
};

VisualEmojiStatusCacheState &VisualEmojiStatusCache() {
	static VisualEmojiStatusCacheState state;
	return state;
}

void EnsureVisualEmojiStatusLoaded() {
	auto &s = VisualEmojiStatusCache();
	if (s.loaded) {
		return;
	}
	s.loaded = true;
	s.peerEmoji.clear();
	const auto obj = ReadJsonObject(VisualEmojiStatusConfigPath());
	const auto mapObj = obj.value(u"peers"_q).toObject();
	for (auto it = mapObj.begin(); it != mapObj.end(); ++it) {
		bool okId = false;
		bool okDoc = false;
		const int64 did = it.key().toLongLong(&okId);
		const uint64 doc = it.value().toString().toULongLong(&okDoc);
		if (okId && okDoc && did != 0 && doc != 0) {
			s.peerEmoji[did] = DocumentId(doc);
		}
	}
}

} // namespace

DocumentId VisualEmojiStatusId(not_null<const PeerData*> peer) {
	if (VisualBadgeMode(peer) == 5) {
		return DocumentId(0);
	}
	EnsureVisualEmojiStatusLoaded();
	const auto &m = VisualEmojiStatusCache().peerEmoji;
	const auto it = m.find(VisualDialogId(peer));
	return (it != m.end()) ? it->second : DocumentId(0);
}

void SetVisualEmojiStatusId(int64 dialogId, DocumentId docId) {
	EnsureVisualEmojiStatusLoaded();
	auto &m = VisualEmojiStatusCache().peerEmoji;
	if (docId == 0) {
		m.erase(dialogId);
	} else {
		m[dialogId] = docId;
	}
	QJsonObject peersObj;
	for (const auto &[id, d] : m) {
		if (d != 0) {
			peersObj.insert(QString::number(id), QString::number(uint64(d)));
		}
	}
	QJsonObject root;
	root.insert(u"peers"_q, peersObj);
	WriteJsonAtomic(VisualEmojiStatusConfigPath(), root);
	RepaintAllTopLevelWidgets();
}

int CheckmarkStyleMode() {
	EnsureCheckmarksLoaded();
	return CheckmarksCache().mode;
}

QString CheckmarkStyleSummary() {
	EnsureCheckmarksLoaded();
	const auto &s = CheckmarksCache();
	if (s.mode == 1) {
		return u"Точка (●)"_q;
	}
	if (s.mode == 2) {
		return u"Свои PNG"_q;
	}
	if (s.mode == 3) {
		return u"Эмодзи (%1 / %2)"_q.arg(s.deliveredEmoji, s.readEmoji);
	}
	return u"Классика (✓✓)"_q;
}

bool PaintCustomCheckmark(
		QPainter &p,
		const QRect &rect,
		bool isRead,
		const QColor &color) {
	EnsureCheckmarksLoaded();
	const auto &s = CheckmarksCache();
	if (s.mode == 0) {
		return false;
	}
	if (s.mode == 1) {
		p.save();
		p.setRenderHint(QPainter::Antialiasing, true);
		const QPointF center(
			rect.x() + rect.width() * 0.5,
			rect.y() + rect.height() * 0.5);
		if (isRead) {
			p.setPen(Qt::NoPen);
			p.setBrush(color);
			p.drawEllipse(center, 3.5, 3.5);
		} else {
			QColor ringColor = color;
			ringColor.setAlphaF(std::min(1.0, ringColor.alphaF() * 0.85));
			p.setPen(QPen(ringColor, 1.4));
			p.setBrush(Qt::NoBrush);
			p.drawEllipse(center, 3.1, 3.1);
		}
		p.restore();
		return true;
	}
	if (s.mode == 2) {
		const QImage &img = isRead ? s.readImg : s.deliveredImg;
		if (img.isNull()) {
			return false;
		}
		const double side = double(std::clamp(
			std::min(rect.width(), rect.height()),
			12,
			16));
		const QRectF dst(
			rect.x() + (rect.width() - side) * 0.5,
			rect.y() + (rect.height() - side) * 0.5,
			side,
			side);
		p.save();
		p.setRenderHints(
			QPainter::Antialiasing | QPainter::SmoothPixmapTransform,
			true);
		p.drawImage(dst, img);
		p.restore();
		return true;
	}
	if (s.mode == 3) {
		const QString &glyph = isRead ? s.readEmoji : s.deliveredEmoji;
		if (glyph.isEmpty()) {
			return false;
		}
		p.save();
		p.setRenderHints(
			QPainter::Antialiasing | QPainter::TextAntialiasing,
			true);
		QFont emojiFont(u"Segoe UI Emoji"_q);
		emojiFont.setPixelSize(std::clamp(std::min(rect.width(), rect.height()) - 2, 10, 14));
		p.setFont(emojiFont);
		p.setPen(color);
		p.drawText(rect, Qt::AlignCenter, glyph);
		p.restore();
		return true;
	}
	return false;
}

void ShowCheckmarkStudioBox(not_null<Window::SessionController*> controller) {
	EnsureCheckmarksLoaded();
	const auto weakCtrl = base::make_weak(controller);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Галочки прочтения"_q));
		box->setWidth(st::boxWideWidth);

		const QPointer<Ui::GenericBox> weakBox = box.get();
		const auto container = box->verticalLayout();

		const auto preview = container->add(object_ptr<Ui::RpWidget>(container));
		preview->resize(st::boxWideWidth, 74);
		preview->setMinimumHeight(74);
		const QPointer<Ui::RpWidget> weakPreview = preview;
		preview->paintRequest(
		) | rpl::on_next([=] {
			if (!weakPreview) {
				return;
			}
			QPainter p(weakPreview.data());
			p.setRenderHints(
				QPainter::Antialiasing | QPainter::SmoothPixmapTransform,
				true);
			const int w = weakPreview->width();
			const int h = weakPreview->height();
			const int pad = 22;
			const int gap = 12;
			const int cardW = std::max(80, (w - pad * 2 - gap) / 2);
			const int cardH = h - 12;

			auto paintCard = [&](int x, const QString &caption, const QString &timeStr, bool isRead) {
				const QRect cardRect(x, 6, cardW, cardH);
				QPainterPath path;
				path.addRoundedRect(cardRect, 10, 10);
				p.fillPath(path, st::windowBgOver->c);

				p.setFont(st::semiboldFont);
				p.setPen(st::windowFg->c);
				p.drawText(
					QRect(x + 12, 12, cardW - 24, 20),
					Qt::AlignLeft | Qt::AlignVCenter,
					caption);

				p.setFont(st::normalFont);
				p.setPen(st::windowSubTextFg->c);
				const QRect timeRect(x + 12, 36, cardW - 44, 20);
				p.drawText(timeRect, Qt::AlignLeft | Qt::AlignVCenter, timeStr);

				const QRect iconRect(x + cardW - 30, 38, 18, 16);
				const QColor fg = st::windowActiveTextFg->c;
				if (!PaintCustomCheckmark(p, iconRect, isRead, fg)) {
					DrawClassicCheckmarkPreview(p, iconRect, isRead, fg);
				}
			};

			paintCard(pad, u"Доставлено"_q, u"12:00"_q, false);
			paintCard(pad + cardW + gap, u"Прочитано"_q, u"12:01"_q, true);
		}, preview->lifetime());

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Стиль галочек"_q));

		const auto modeGroup = std::make_shared<Ui::RadiobuttonGroup>(
			CheckmarkStyleMode());
		const std::pair<int, QString> modes[] = {
			{ 0, u"Классические (✓✓)"_q },
			{ 1, u"Минималистичная точка (●)"_q },
			{ 2, u"Свои PNG (доставлено / прочитано)"_q },
			{ 3, u"Эмодзи-галочки (👀 / 🔥, 💎 / 👑 и любые свои)"_q },
		};
		for (const auto &[val, label] : modes) {
			box->addRow(object_ptr<Ui::Radiobutton>(
				container,
				modeGroup,
				val,
				label,
				st::autolockButton));
		}

		modeGroup->setChangedCallback([=](int value) {
			SaveCheckmarksMode(value);
			if (weakPreview) {
				weakPreview->update();
			}
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Галочки прочтения: %1"_q.arg(CheckmarkStyleSummary()));
			}
		});

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Эмодзи вместо галочек (быстрые наборы и свои)"_q));
		const auto delivEmojiField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"Эмодзи «Доставлено» (напр. 👀)"_q),
			CheckmarksCache().deliveredEmoji));
		const auto readEmojiField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"Эмодзи «Прочитано» (напр. 🔥)"_q),
			CheckmarksCache().readEmoji));
		const QPointer<Ui::InputField> weakDelivField = delivEmojiField;
		const QPointer<Ui::InputField> weakReadField = readEmojiField;

		auto applyEmojiPair = [=](const QString &d, const QString &r) {
			if (weakDelivField) weakDelivField->setText(d);
			if (weakReadField) weakReadField->setText(r);
			SaveCheckmarksConfig(3, d, r);
			if (weakBox) {
				modeGroup->setValue(3);
				if (weakPreview) weakPreview->update();
			}
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Эмодзи-галочки применены: %1 / %2"_q.arg(d, r));
			}
		};

		const std::pair<QString, QString> presets[] = {
			{ u"👀"_q, u"🔥"_q },
			{ u"💎"_q, u"👑"_q },
			{ u"🤍"_q, u"💜"_q },
			{ u"🌙"_q, u"⭐"_q },
			{ u"🫧"_q, u"⚡"_q },
		};
		for (const auto &[d, r] : presets) {
			container->add(object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(u"Набор: %1 (доставлено)  →  %2 (прочитано)"_q.arg(d, r)),
				st::infoProfileButton))->setClickedCallback([=] {
				applyEmojiPair(d, r);
			});
		}
		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Применить свои эмодзи из полей выше"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			const auto d = weakDelivField ? weakDelivField->getLastText().trimmed() : u"👀"_q;
			const auto r = weakReadField ? weakReadField->getLastText().trimmed() : u"🔥"_q;
			applyEmojiPair(d.isEmpty() ? u"👀"_q : d, r.isEmpty() ? u"🔥"_q : r);
		});

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Свои PNG-файлы"_q));

		auto pngStatusText = [] {
			EnsureCheckmarksLoaded();
			const auto &s = CheckmarksCache();
			const auto d = s.deliveredImg.isNull() ? u"не задано"_q : u"задано"_q;
			const auto r = s.readImg.isNull() ? u"не задано"_q : u"задано"_q;
			return u"Доставлено: %1  •  Прочитано: %2"_q.arg(d, r);
		};
		const auto statusVar = std::make_shared<rpl::variable<QString>>(pngStatusText());
		box->addRow(object_ptr<Ui::FlatLabel>(
			container,
			statusVar->value(),
			st::boxDividerLabel));

		auto makePickHandler = [=](bool isRead) {
			return [=] {
				if (!weakBox) {
					return;
				}
				const auto title = isRead
					? u"Выберите PNG для статуса «Прочитано»"_q
					: u"Выберите PNG для статуса «Доставлено»"_q;
				FileDialog::GetOpenPath(
					weakBox.data(),
					title,
					FileDialog::ImagesFilter(),
					[=](FileDialog::OpenResult &&res) {
						if (res.paths.isEmpty()) {
							return;
						}
						QString err;
						if (!SaveNormalizedPngAtomic(
								res.paths.front(),
								CheckmarkPngPath(isRead),
								128,
								false,
								&err)) {
							if (const auto ctrl = weakCtrl.get()) {
								ctrl->showToast(err);
							}
							return;
						}
						ReloadCheckmarksCache();
						SaveCheckmarksMode(2);
						if (weakBox) {
							modeGroup->setValue(2);
							*statusVar = pngStatusText();
							if (weakPreview) {
								weakPreview->update();
							}
						}
						if (const auto ctrl = weakCtrl.get()) {
							ctrl->showToast(isRead
								? u"PNG для «Прочитано» сохранено и применено"_q
								: u"PNG для «Доставлено» сохранено и применено"_q);
						}
					});
			};
		};

		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Выбрать PNG для «Доставлено»..."_q),
			st::infoProfileButton))->setClickedCallback(makePickHandler(false));

		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Выбрать PNG для «Прочитано»..."_q),
			st::infoProfileButton))->setClickedCallback(makePickHandler(true));

		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Сбросить свои PNG и вернуть классику"_q),
			st::infoBlockButton))->setClickedCallback([=] {
			QFile::remove(CheckmarkPngPath(false));
			QFile::remove(CheckmarkPngPath(true));
			ReloadCheckmarksCache();
			SaveCheckmarksMode(0);
			if (weakBox) {
				modeGroup->setValue(0);
				*statusVar = pngStatusText();
				if (weakPreview) {
					weakPreview->update();
				}
			}
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Галочки сброшены к классическим (✓✓)"_q);
			}
		});

		box->addButton(rpl::single(u"Готово"_q), [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
		});
	}));
}

int CustomSectionIconCount() {
	EnsureSectionIconsLoaded();
	return int(SectionIconsCache().keyToFile.size());
}

void BindSectionCustomIcon(
		Ui::SettingsButton *button,
		const QString &sectionKey,
		const style::SettingsButton *stPtr) {
	if (!button || sectionKey.isEmpty()) {
		return;
	}
	const auto &st = stPtr ? *stPtr : st::settingsButton;

	const int maxIconSide = style::ConvertScale(56);
	QPointer<QWidget> defaultIcon;
	for (auto *obj : button->children()) {
		auto *w = qobject_cast<QWidget*>(obj);
		if (!w) {
			continue;
		}
		if (w->testAttribute(Qt::WA_TransparentForMouseEvents)
			&& !dynamic_cast<Ui::FlatLabel*>(w)
			&& w->width() > 0 && w->width() <= maxIconSide
			&& w->height() > 0 && w->height() <= maxIconSide) {
			defaultIcon = w;
			break;
		}
	}

	const auto overlay = Ui::CreateChild<Ui::RpWidget>(button);
	const QPointer<Ui::RpWidget> weakOverlay = overlay;
	const int side = (defaultIcon && defaultIcon->width() >= style::ConvertScale(18))
		? std::clamp(defaultIcon->width(), style::ConvertScale(20), style::ConvertScale(32))
		: style::ConvertScale(24);
	overlay->setAttribute(Qt::WA_TransparentForMouseEvents);
	overlay->resize(side, side);
	overlay->raise();

	button->sizeValue(
	) | rpl::on_next([=, left = st.iconLeft](QSize size) {
		if (weakOverlay) {
			const int x = (defaultIcon && defaultIcon->x() > 0) ? defaultIcon->x() : left;
			weakOverlay->moveToLeft(
				x,
				(size.height() - side) / 2,
				size.width());
		}
	}, overlay->lifetime());

	overlay->paintRequest(
	) | rpl::on_next([=] {
		if (!weakOverlay) {
			return;
		}
		const QImage img = CachedSectionIconImage(sectionKey);
		if (img.isNull()) {
			return;
		}
		QPainter p(weakOverlay.data());
		p.setRenderHints(
			QPainter::Antialiasing | QPainter::SmoothPixmapTransform,
			true);
		QPainterPath clip;
		const double radius = double(side) * 0.25;
		clip.addRoundedRect(QRectF(0.0, 0.0, double(side), double(side)), radius, radius);
		p.setClipPath(clip);
		p.drawImage(QRectF(0.0, 0.0, double(side), double(side)), img);
	}, overlay->lifetime());

	SectionIconsChangedStream().events_starting_with(
		{}
	) | rpl::on_next([=] {
		const bool has = HasCustomSectionIcon(sectionKey);
		if (defaultIcon) {
			defaultIcon->setVisible(!has);
		}
		if (weakOverlay) {
			weakOverlay->setVisible(has);
			if (has) {
				weakOverlay->update();
			}
		}
	}, overlay->lifetime());
}

void ShowSectionIconStudioBox(not_null<Window::SessionController*> controller) {
	EnsureSectionIconsLoaded();
	const auto weakCtrl = base::make_weak(controller);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Иконки разделов"_q));
		box->setWidth(st::boxWideWidth);

		const QPointer<Ui::GenericBox> weakBox = box.get();
		const auto container = box->verticalLayout();

		auto summaryProducer = SectionIconsChangedStream().events_starting_with(
			{}
		) | rpl::map([] {
			return u"Настроено кастомных иконок: %1 из %2. Выберите 1 фото сразу для всех разделов или настройте каждый раздел отдельно."_q
				.arg(CustomSectionIconCount())
				.arg(SectionIconCatalog().size());
		});
		box->addRow(object_ptr<Ui::FlatLabel>(
			container,
			std::move(summaryProducer),
			st::boxLabel));

		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"1 фото → на все разделы"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			if (!weakBox) {
				return;
			}
			FileDialog::GetOpenPath(
				weakBox.data(),
				u"Выберите фото или PNG для всех разделов"_q,
				FileDialog::ImagesFilter(),
				[=](FileDialog::OpenResult &&res) {
					if (res.paths.isEmpty()) {
						return;
					}
					QString err;
					if (!SetAllSectionIconsFromFile(res.paths.front(), &err)) {
						if (const auto ctrl = weakCtrl.get()) {
							ctrl->showToast(err);
						}
						return;
					}
					if (const auto ctrl = weakCtrl.get()) {
						ctrl->showToast(u"Иконка применена ко всем разделам настроек"_q);
					}
				});
		});

		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Сбросить все иконки"_q),
			st::infoBlockButton))->setClickedCallback([=] {
			ResetAllSectionIcons();
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Все иконки разделов сброшены к стандартным"_q);
			}
		});

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Отдельные разделы"_q));

		for (const auto &entry : SectionIconCatalog()) {
			const auto key = entry.key;
			const auto title = entry.title;

			auto rowTitle = SectionIconsChangedStream().events_starting_with(
				{}
			) | rpl::map([=] {
				return HasCustomSectionIcon(key)
					? (title + u"  •  Своя PNG"_q)
					: title;
			});

			const auto btn = container->add(object_ptr<Ui::SettingsButton>(
				container,
				std::move(rowTitle),
				st::settingsButton));
			const auto thumb = Ui::CreateChild<Ui::RpWidget>(btn);
			const QPointer<Ui::RpWidget> weakThumb = thumb;
			constexpr int kThumbSide = 24;
			thumb->setAttribute(Qt::WA_TransparentForMouseEvents);
			thumb->resize(kThumbSide, kThumbSide);
			thumb->show();
			btn->sizeValue(
			) | rpl::on_next([=](QSize sz) {
				if (weakThumb) {
					weakThumb->moveToLeft(
						st::settingsButton.iconLeft,
						(sz.height() - kThumbSide) / 2,
						sz.width());
				}
			}, thumb->lifetime());
			thumb->paintRequest(
			) | rpl::on_next([=] {
				if (!weakThumb) {
					return;
				}
				QPainter p(weakThumb.data());
				p.setRenderHints(
					QPainter::Antialiasing | QPainter::SmoothPixmapTransform,
					true);
				const QRectF r(0.0, 0.0, double(kThumbSide), double(kThumbSide));
				QPainterPath clip;
				clip.addRoundedRect(r, 6.0, 6.0);
				const QImage img = CachedSectionIconImage(key);
				if (!img.isNull()) {
					p.setClipPath(clip);
					p.drawImage(r, img);
				} else {
					p.fillPath(clip, st::windowBgOver->c);
					p.setPen(QPen(st::windowSubTextFg->c, 1.2));
					p.drawRoundedRect(r.adjusted(1.0, 1.0, -1.0, -1.0), 5.0, 5.0);
				}
			}, thumb->lifetime());
			SectionIconsChangedStream().events(
			) | rpl::on_next([=] {
				if (weakThumb) {
					weakThumb->update();
				}
			}, thumb->lifetime());

			btn->setClickedCallback([=] {
				auto openPicker = [=](QWidget *parentWidget) {
					if (!parentWidget) {
						return;
					}
					FileDialog::GetOpenPath(
						parentWidget,
						u"Выберите PNG-иконку для «%1»"_q.arg(title),
						FileDialog::ImagesFilter(),
						[=](FileDialog::OpenResult &&res) {
							if (res.paths.isEmpty()) {
								return;
							}
							QString err;
							if (!SetCustomSectionIconFromFile(key, res.paths.front(), &err)) {
								if (const auto ctrl = weakCtrl.get()) {
									ctrl->showToast(err);
								}
								return;
							}
							if (const auto ctrl = weakCtrl.get()) {
								ctrl->showToast(u"Иконка обновлена: %1"_q.arg(title));
							}
						});
				};

				if (!HasCustomSectionIcon(key)) {
					openPicker(weakBox.data());
					return;
				}

				const auto ctrl = weakCtrl.get();
				if (!ctrl) {
					return;
				}
				ctrl->show(Box([=](not_null<Ui::GenericBox*> actionBox) {
					actionBox->setTitle(rpl::single(title));
					const QPointer<Ui::GenericBox> weakActionBox = actionBox.get();
					const auto body = actionBox->verticalLayout();

					const auto bigPreview = body->add(object_ptr<Ui::RpWidget>(body));
					bigPreview->resize(st::boxWidth, 84);
					bigPreview->setMinimumHeight(84);
					const QPointer<Ui::RpWidget> weakBig = bigPreview;
					bigPreview->paintRequest(
					) | rpl::on_next([=] {
						if (!weakBig) {
							return;
						}
						const QImage img = CachedSectionIconImage(key);
						if (img.isNull()) {
							return;
						}
						QPainter p(weakBig.data());
						p.setRenderHints(
							QPainter::Antialiasing | QPainter::SmoothPixmapTransform,
							true);
						const double side = 64.0;
						const QRectF r(
							(weakBig->width() - side) * 0.5,
							10.0,
							side,
							side);
						QPainterPath clip;
						clip.addRoundedRect(r, 14.0, 14.0);
						p.setClipPath(clip);
						p.drawImage(r, img);
					}, bigPreview->lifetime());

					body->add(object_ptr<Ui::SettingsButton>(
						body,
						rpl::single(u"Заменить PNG-иконку..."_q),
						st::infoProfileButton))->setClickedCallback([=] {
						if (weakActionBox) {
							weakActionBox->closeBox();
						}
						openPicker(weakBox.data());
					});

					body->add(object_ptr<Ui::SettingsButton>(
						body,
						rpl::single(u"Сбросить этот раздел к стандартной"_q),
						st::infoBlockButton))->setClickedCallback([=] {
						ResetSingleSectionIcon(key);
						if (weakActionBox) {
							weakActionBox->closeBox();
						}
						if (const auto c = weakCtrl.get()) {
							c->showToast(u"Иконка раздела сброшена: %1"_q.arg(title));
						}
					});

					actionBox->addButton(rpl::single(u"Отмена"_q), [=] {
						if (weakActionBox) {
							weakActionBox->closeBox();
						}
					});
				}));
			});
		}

		box->addButton(rpl::single(u"Готово"_q), [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
		});
	}));
}

std::optional<int64> ParseDurationMs(const QString &raw) {
	const auto k = raw.trimmed().toLower();
	if (k.isEmpty()) {
		return std::nullopt;
	}
	if (k == u"0"_q || k == u"off"_q || k == u"выкл"_q || k == u"stop"_q || k == u"disable"_q) {
		return int64(0);
	}
	static const QRegularExpression kRe(
		uR"(^(\d+(?:[.,]\d+)?)\s*(ms|мс|s|sec|сек|с|m|min|мин|м|h|hr|ч|d|д)?$)"_q,
		QRegularExpression::CaseInsensitiveOption);
	const auto m = kRe.match(k);
	if (!m.hasMatch()) {
		return std::nullopt;
	}
	auto numStr = m.captured(1);
	numStr.replace(',', '.');
	bool ok = false;
	const double num = numStr.toDouble(&ok);
	if (!ok || num <= 0.0) {
		return std::nullopt;
	}
	const auto unit = m.captured(2).toLower();
	double mult = 1000.0;
	if (unit == u"ms"_q || unit == u"мс"_q) {
		mult = 1.0;
	} else if (unit == u"m"_q || unit == u"min"_q || unit == u"мин"_q || unit == u"м"_q) {
		mult = 60000.0;
	} else if (unit == u"h"_q || unit == u"hr"_q || unit == u"ч"_q) {
		mult = 3600000.0;
	} else if (unit == u"d"_q || unit == u"д"_q) {
		mult = 86400000.0;
	}
	const double rawMs = num * mult;
	if (!std::isfinite(rawMs)) {
		return std::nullopt;
	}
	const double clampedMs = std::clamp(rawMs, 50.0, 604800000.0);
	return static_cast<int64>(std::llround(clampedMs));
}

QString FormatDurationMs(int64 ms) {
	if (ms <= 0) {
		return u"выкл"_q;
	}
	if (ms < 1000 || (ms % 1000 != 0)) {
		return u"%1 мс"_q.arg(ms);
	}
	return FormatDurationShort(int(ms / 1000));
}

int64 AutoDeleteOutgoingMs(int64 dialogId) {
	EnsureAutoDelMsLoaded();
	const auto &msMap = AutoDelMsCache().peerMs;
	if (const auto it = msMap.find(dialogId); it != msMap.end() && it->second > 0) {
		return it->second;
	}
	const int legacySec = AyuSettings::getInstance().autoDeleteOutgoingSeconds(dialogId);
	return legacySec > 0 ? (int64(legacySec) * 1000) : int64(0);
}

void SetAutoDeleteOutgoingMs(int64 dialogId, int64 ms) {
	EnsureAutoDelMsLoaded();
	auto &msMap = AutoDelMsCache().peerMs;
	if (ms <= 0) {
		msMap.erase(dialogId);
		AyuSettings::getInstance().setAutoDeleteOutgoingSeconds(dialogId, 0);
	} else {
		const int64 clamped = std::clamp<int64>(ms, 50, 604800000);
		msMap[dialogId] = clamped;
		if (clamped >= 1000 && (clamped % 1000 == 0)) {
			AyuSettings::getInstance().setAutoDeleteOutgoingSeconds(
				dialogId,
				int(clamped / 1000));
		} else {
			AyuSettings::getInstance().setAutoDeleteOutgoingSeconds(dialogId, 0);
		}
	}
	SaveAutoDelMsConfig();
}

void ClearAllAutoDeleteOutgoingTimers() {
	EnsureAutoDelMsLoaded();
	AutoDelMsCache().peerMs.clear();
	SaveAutoDelMsConfig();
	AyuSettings::getInstance().clearAutoDeleteOutgoingPeers();
}

int ActiveAutoDeleteTimerCount() {
	EnsureAutoDelMsLoaded();
	std::set<int64> ids;
	for (const auto &[id, ms] : AutoDelMsCache().peerMs) {
		if (ms > 0) {
			ids.insert(id);
		}
	}
	for (const auto &[id, sec] : AyuSettings::getInstance().autoDeleteOutgoingPeers()) {
		if (sec > 0) {
			ids.insert(id);
		}
	}
	return int(ids.size());
}

void ShowAutoDeleteTimerBox(
		not_null<Window::SessionController*> controller,
		PeerData *targetPeer) {
	EnsureAutoDelMsLoaded();
	const auto weakCtrl = base::make_weak(controller);
	PeerData *activePeer = targetPeer ? targetPeer : controller->activeChatCurrent().peer();
	const int64 initialDialogId = activePeer ? getDialogIdFromPeer(activePeer) : int64(0);
	const QString activeChatCaption = activePeer
		? u"Текущий чат: %1 (таймер: %2)"_q.arg(
			FormatPeerDisplayName(initialDialogId),
			FormatDurationMs(AutoDeleteOutgoingMs(initialDialogId)))
		: u"Откройте чат или введите ID чата/пользователя ниже."_q;

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Таймеры автоудаления"_q));
		box->setWidth(st::boxWideWidth);

		const QPointer<Ui::GenericBox> weakBox = box.get();
		const auto container = box->verticalLayout();

		box->addRow(object_ptr<Ui::FlatLabel>(
			container,
			rpl::single(activeChatCaption),
			st::boxLabel));

		const auto peerIdField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"ID чата или пользователя"_q),
			initialDialogId != 0 ? QString::number(initialDialogId) : QString()));

		const int64 curMs = initialDialogId != 0 ? AutoDeleteOutgoingMs(initialDialogId) : 0;
		int initialUnit = 1; // 0 = ms, 1 = s, 2 = min, 3 = h
		QString initialValue = u"30"_q;
		if (curMs > 0) {
			if (curMs < 1000 || (curMs % 1000 != 0)) {
				initialUnit = 0;
				initialValue = QString::number(curMs);
			} else if (curMs % 3600000 == 0) {
				initialUnit = 3;
				initialValue = QString::number(curMs / 3600000);
			} else if (curMs % 60000 == 0) {
				initialUnit = 2;
				initialValue = QString::number(curMs / 60000);
			} else {
				initialUnit = 1;
				initialValue = QString::number(curMs / 1000);
			}
		}

		const auto valueField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"Значение времени (напр. 500 или 30)"_q),
			initialValue));

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Единицы измерения"_q));

		const auto unitGroup = std::make_shared<Ui::RadiobuttonGroup>(initialUnit);
		const std::pair<int, QString> units[] = {
			{ 0, u"Миллисекунды (мс)"_q },
			{ 1, u"Секунды (сек)"_q },
			{ 2, u"Минуты (мин)"_q },
			{ 3, u"Часы (ч)"_q },
		};
		for (const auto &[uVal, uLabel] : units) {
			box->addRow(object_ptr<Ui::Radiobutton>(
				container,
				unitGroup,
				uVal,
				uLabel,
				st::autolockButton));
		}

		auto resolveTargetId = [=]() -> int64 {
			bool ok = false;
			const int64 parsed = peerIdField->getLastText().trimmed().toLongLong(&ok);
			return (ok && parsed != 0) ? parsed : int64(0);
		};

		auto reopenBox = [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
			if (const auto ctrl = weakCtrl.get()) {
				ShowAutoDeleteTimerBox(ctrl, nullptr);
			}
		};

		Ui::AddSkip(container);
		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Применить таймер к этому чату"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			const int64 did = resolveTargetId();
			if (did == 0) {
				if (const auto ctrl = weakCtrl.get()) {
					ctrl->showToast(u"Укажите корректный ID чата или откройте нужный чат"_q);
				}
				return;
			}
			auto rawNum = valueField->getLastText().trimmed();
			rawNum.replace(',', '.');
			bool ok = false;
			const double num = rawNum.toDouble(&ok);
			if (!ok || !std::isfinite(num) || num <= 0.0) {
				if (const auto ctrl = weakCtrl.get()) {
					ctrl->showToast(u"Введите положительное число"_q);
				}
				return;
			}
			const int u = unitGroup->current();
			const double mult = (u == 0) ? 1.0 : (u == 1) ? 1000.0 : (u == 2) ? 60000.0 : 3600000.0;
			const double rawMs = num * mult;
			const double clampedMs = std::isfinite(rawMs) ? std::clamp(rawMs, 50.0, 604800000.0) : 604800000.0;
			const int64 ms = static_cast<int64>(std::llround(clampedMs));
			SetAutoDeleteOutgoingMs(did, ms);
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Таймер автоудаления задан: %1"_q.arg(FormatDurationMs(ms)));
			}
			reopenBox();
		});

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Быстрые пресеты"_q));
		const std::pair<QString, int64> presets[] = {
			{ u"200 мс"_q, 200 },
			{ u"500 мс"_q, 500 },
			{ u"5 сек"_q, 5000 },
			{ u"30 сек"_q, 30000 },
			{ u"5 мин"_q, 300000 },
			{ u"1 ч"_q, 3600000 },
		};
		for (const auto &[pLabel, pMs] : presets) {
			container->add(object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(u"Установить %1"_q.arg(pLabel)),
				st::infoProfileButton))->setClickedCallback([=] {
				const int64 did = resolveTargetId();
				if (did == 0) {
					if (const auto ctrl = weakCtrl.get()) {
						ctrl->showToast(u"Укажите ID чата или откройте чат"_q);
					}
					return;
				}
				SetAutoDeleteOutgoingMs(did, pMs);
				if (const auto ctrl = weakCtrl.get()) {
					ctrl->showToast(u"Таймер автоудаления: %1"_q.arg(FormatDurationMs(pMs)));
				}
				reopenBox();
			});
		}

		std::map<int64, int64> merged;
		for (const auto &[id, sec] : AyuSettings::getInstance().autoDeleteOutgoingPeers()) {
			if (sec > 0) {
				merged[id] = int64(sec) * 1000;
			}
		}
		for (const auto &[id, ms] : AutoDelMsCache().peerMs) {
			if (ms > 0) {
				merged[id] = ms;
			}
		}

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(
			container,
			rpl::single(u"Активные таймеры (%1)"_q.arg(merged.size())));

		if (merged.empty()) {
			box->addRow(object_ptr<Ui::FlatLabel>(
				container,
				rpl::single(u"Активных таймеров пока нет. Можно также писать .autodel 500ms / 10s / 5m / 1h в любом чате."_q),
				st::boxDividerLabel));
		} else {
			for (const auto &[id, ms] : merged) {
				const auto rowLabel = u"%1 — %2 (удалить)"_q.arg(
					FormatPeerDisplayName(id),
					FormatDurationMs(ms));
				container->add(object_ptr<Ui::SettingsButton>(
					container,
					rpl::single(rowLabel),
					st::infoProfileButton))->setClickedCallback([=] {
					SetAutoDeleteOutgoingMs(id, 0);
					if (const auto ctrl = weakCtrl.get()) {
						ctrl->showToast(u"Таймер удалён для ID %1"_q.arg(id));
					}
					reopenBox();
				});
			}

			container->add(object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(u"Сбросить все таймеры"_q),
				st::infoBlockButton))->setClickedCallback([=] {
				ClearAllAutoDeleteOutgoingTimers();
				if (const auto ctrl = weakCtrl.get()) {
					ctrl->showToast(u"Все таймеры автоудаления сброшены"_q);
				}
				reopenBox();
			});
		}

		box->addButton(rpl::single(u"Закрыть"_q), [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
		});
	}));
}

void ShowShadowIgnoreManagerBox(not_null<Window::SessionController*> controller) {
	const auto weakCtrl = base::make_weak(controller);
	PeerData *activePeer = controller->activeChatCurrent().peer();
	const int64 activeDialogId = (activePeer && !activePeer->isSelf())
		? getDialogIdFromPeer(activePeer)
		: int64(0);

	const auto &rawSet = AyuSettings::getInstance().shadowBanIds();
	std::vector<int64> ids(rawSet.begin(), rawSet.end());
	std::sort(ids.begin(), ids.end());

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Менеджер Теневого Игнора"_q));
		box->setWidth(st::boxWideWidth);

		const QPointer<Ui::GenericBox> weakBox = box.get();
		const auto container = box->verticalLayout();

		auto reopenBox = [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
			if (const auto ctrl = weakCtrl.get()) {
				ShowShadowIgnoreManagerBox(ctrl);
			}
		};

		box->addRow(object_ptr<Ui::FlatLabel>(
			container,
			rpl::single(
				u"Теневой игнор полностью скрывает сообщения выбранных пользователей и каналов локально без блокировки в Telegram.\nСейчас в списке: %1"_q
					.arg(ids.size())),
			st::boxLabel));

		if (activeDialogId != 0) {
			const bool alreadyBanned = AyuSettings::getInstance().isShadowBanned(activeDialogId);
			const auto btnText = alreadyBanned
				? u"Убрать текущий чат из игнора (%1)"_q.arg(FormatPeerDisplayName(activeDialogId))
				: u"Добавить текущий чат в игнор (%1)"_q.arg(FormatPeerDisplayName(activeDialogId));
			container->add(object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(btnText),
				alreadyBanned ? st::infoBlockButton : st::infoProfileButton))->setClickedCallback([=] {
				if (alreadyBanned) {
					AyuSettings::getInstance().removeShadowBan(activeDialogId);
					if (const auto ctrl = weakCtrl.get()) {
						ctrl->showToast(u"Убрано из Теневого Игнора: %1"_q.arg(activeDialogId));
					}
				} else {
					AyuSettings::getInstance().addShadowBan(activeDialogId);
					if (const auto ctrl = weakCtrl.get()) {
						ctrl->showToast(u"Добавлено в Теневой Игнор: %1"_q.arg(activeDialogId));
					}
				}
				reopenBox();
			});
		}

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Добавить по ID"_q));

		const auto idField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"ID пользователя или канала (напр. 123456789)"_q)));

		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Добавить в Теневой Игнор"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			bool ok = false;
			const int64 parsedId = idField->getLastText().trimmed().toLongLong(&ok);
			if (!ok || parsedId == 0) {
				if (const auto ctrl = weakCtrl.get()) {
					ctrl->showToast(u"Введите корректный числовой ID"_q);
				}
				return;
			}
			AyuSettings::getInstance().addShadowBan(parsedId);
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Добавлено в Теневой Игнор: %1"_q.arg(parsedId));
			}
			reopenBox();
		});

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(
			container,
			rpl::single(u"Список Теневого Игнора (%1)"_q.arg(ids.size())));

		if (ids.empty()) {
			box->addRow(object_ptr<Ui::FlatLabel>(
				container,
				rpl::single(u"Список пуст. Вы можете добавить ID выше или выбрать «Теневой бан» в контекстном меню чата."_q),
				st::boxDividerLabel));
		} else {
			for (const int64 id : ids) {
				const auto rowText = u"%1 — убрать"_q.arg(FormatPeerDisplayName(id));
				container->add(object_ptr<Ui::SettingsButton>(
					container,
					rpl::single(rowText),
					st::infoProfileButton))->setClickedCallback([=] {
					AyuSettings::getInstance().removeShadowBan(id);
					if (const auto ctrl = weakCtrl.get()) {
						ctrl->showToast(u"Убрано из Теневого Игнора: %1"_q.arg(id));
					}
					reopenBox();
				});
			}

			container->add(object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(u"Очистить весь список Теневого Игнора"_q),
				st::infoBlockButton))->setClickedCallback([=] {
				const auto ctrl = weakCtrl.get();
				if (!ctrl) {
					return;
				}
				ctrl->show(Ui::MakeConfirmBox({
					.text = u"Убрать всех пользователей и каналы (%1) из Теневого Игнора?"_q.arg(ids.size()),
					.confirmed = [=](Fn<void()> close) {
						close();
						const auto copy = AyuSettings::getInstance().shadowBanIds();
						for (const int64 id : copy) {
							AyuSettings::getInstance().removeShadowBan(id);
						}
						if (const auto c = weakCtrl.get()) {
							c->showToast(u"Список Теневого Игнора полностью очищен"_q);
						}
						reopenBox();
					},
					.confirmText = u"Очистить"_q,
					.cancelText = u"Отмена"_q,
				}));
			});
		}

		box->addButton(rpl::single(u"Закрыть"_q), [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
		});
	}));
}

} // namespace MediaTok
