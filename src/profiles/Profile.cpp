#include "Profile.h"
#include "ProfileStorage.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QWebEngineProfile>
#include <QWebEngineProfileBuilder>

namespace {
constexpr int kHttpCacheMaxSizeBytes = 64 * 1024 * 1024;
}

Profile::Profile(const QString& providerId, const QString& accountId, const QString& name,
                 QObject* parent)
  : QObject(parent)
  , m_providerId(providerId)
  , m_accountId(accountId)
  , m_name(name.isEmpty() ? accountId : name)
  , m_webEngineProfile(nullptr)
  , m_refCount(0) {
}

Profile::~Profile() {
  releaseWebEngineProfile();
}

void Profile::releaseWebEngineProfile() {
  delete m_webEngineProfile;
  m_webEngineProfile = nullptr;
}

QString Profile::id() const {
  return m_providerId + ":" + m_accountId;
}

QString Profile::storageName() const {
  return m_providerId + "-" + m_accountId;
}

void Profile::setName(const QString& name) {
  if (name.isEmpty() || name == m_name) {
    return;
  }
  m_name = name;
  emit nameChanged(m_name);
}

QString Profile::path() const {
  return ProfileStorage::instance()->profilePath(id());
}

QWebEngineProfile* Profile::webEngineProfile() {
  if (!m_webEngineProfile) {
    ProfileStorage* storage = ProfileStorage::instance();
    const QString profilePath = path();
    const QString storagePath = profilePath + "/storage";
    const QString cachePath = profilePath + "/cache";

    storage->ensureSubdirectory(id(), "storage");
    const bool cacheDirReady = storage->ensureSubdirectory(id(), "cache") &&
                               QFileInfo(cachePath).isDir() && QFileInfo(cachePath).isWritable();

    QWebEngineProfileBuilder builder;
    builder.setPersistentStoragePath(storagePath);
    builder.setPersistentCookiesPolicy(QWebEngineProfile::ForcePersistentCookies);
    builder.setPersistentPermissionsPolicy(
        QWebEngineProfile::PersistentPermissionsPolicy::StoreOnDisk);
    if (cacheDirReady) {
      builder.setCachePath(cachePath);
      builder.setHttpCacheType(QWebEngineProfile::DiskHttpCache);
      builder.setHttpCacheMaximumSize(kHttpCacheMaxSizeBytes);
    } else {
      qWarning() << "[Profile] Cache directory unavailable for" << id() << "at" << cachePath
                 << "- falling back to memory HTTP cache";
      builder.setHttpCacheType(QWebEngineProfile::MemoryHttpCache);
    }

    m_webEngineProfile = builder.createProfile(storageName(), nullptr);
  }
  return m_webEngineProfile;
}

void Profile::ref() {
  ++m_refCount;
}

void Profile::deref() {
  if (m_refCount > 0) {
    --m_refCount;
  }
}
