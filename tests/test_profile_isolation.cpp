#include <QtTest/QtTest>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QWebEnginePage>
#include <QWebEngineProfile>

#include "profiles/Profile.h"
#include "profiles/ProfileManager.h"
#include "SettingsManager.h"

namespace {

class LocalTestServer : public QObject {
  Q_OBJECT
public:
  explicit LocalTestServer(QObject* parent = nullptr)
    : QObject(parent) {
    connect(&m_server, &QTcpServer::newConnection, this, &LocalTestServer::onConnection);
  }

  bool start() { return m_server.listen(QHostAddress::LocalHost, 0); }
  QUrl url(const QString& path = "/") const {
    return QUrl(QString("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(path));
  }

  QStringList receivedCookieHeaders;
  int requestCount = 0;
  int assetRequestCount = 0;

private slots:
  void onConnection() {
    while (QTcpSocket* socket = m_server.nextPendingConnection()) {
      connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
        const QByteArray raw = socket->readAll();
        const QString req = QString::fromUtf8(raw);
        const QString firstLine = req.section("\r\n", 0, 0);
        const QString path = firstLine.section(' ', 1, 1);

        QString cookieHeader;
        for (const QString& line : req.split("\r\n")) {
          if (line.startsWith("Cookie:", Qt::CaseInsensitive)) {
            cookieHeader = line.mid(7).trimmed();
          }
        }
        receivedCookieHeaders.append(cookieHeader);
        ++requestCount;

        QByteArray body;
        QByteArray contentType = "text/html; charset=utf-8";
        QByteArray extraHeaders;
        if (path.startsWith("/set-cookie")) {
          const QString value = path.section("val=", 1, 1);
          extraHeaders =
              QString("Set-Cookie: multai_test=%1; Max-Age=3600; Path=/\r\n").arg(value).toUtf8();
          body = "<html><body><script>localStorage.setItem('k','" + value.toUtf8() +
                 "');</script>Cookie Set</body></html>";
        } else if (path == "/asset.js") {
          ++assetRequestCount;
          contentType = "application/javascript; charset=utf-8";
          extraHeaders = "Cache-Control: public, max-age=3600\r\n";
          body = "window.__multaiCachedAsset = true;";
        } else if (path == "/with-asset") {
          extraHeaders = "Cache-Control: no-store\r\n";
          body = "<html><body><script src=\"/asset.js\"></script>With Asset</body></html>";
        } else {
          extraHeaders = "Cache-Control: public, max-age=3600\r\n";
          body = "<html><body>Cached Page</body></html>";
        }

        const QByteArray response =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: " + contentType + "\r\n" +
            extraHeaders +
            QString("Content-Length: %1\r\nConnection: close\r\n\r\n").arg(body.size()).toUtf8() +
            body;
        socket->write(response);
        socket->flush();
        socket->disconnectFromHost();
        socket->deleteLater();
      });
    }
  }

private:
  QTcpServer m_server;
};

bool loadUrlAndWait(QWebEnginePage* page, const QUrl& url, int timeoutMs = 10000) {
  QEventLoop loop;
  bool ok = false;
  bool done = false;
  QMetaObject::Connection conn =
      QObject::connect(page, &QWebEnginePage::loadFinished, &loop, [&](bool success) {
        ok = success;
        done = true;
        loop.quit();
      });
  QTimer timer;
  timer.setSingleShot(true);
  QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
  timer.start(timeoutMs);
  page->load(url);
  if (!done) {
    loop.exec();
  }
  QObject::disconnect(conn);
  return done && ok;
}

int persistedCookieCount(const QString& storagePath) {
  static int connectionCounter = 0;
  const QString connectionName = QString("cookie-check-%1").arg(++connectionCounter);
  int count = -1;

  {
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connectionName);
    db.setDatabaseName(storagePath + "/Cookies");
    db.setConnectOptions("QSQLITE_OPEN_READONLY");
    if (db.open()) {
      QSqlQuery query(db);
      if (query.exec("SELECT COUNT(*) FROM cookies WHERE name = 'multai_test'") && query.next()) {
        count = query.value(0).toInt();
      }
    }
    db.close();
  }

  QSqlDatabase::removeDatabase(connectionName);
  return count;
}

}  // namespace

class TestProfileIsolation : public QObject {
  Q_OBJECT
private slots:
  void initTestCase();
  void testSeparateProfileInstances();
  void testSeparateProfileDirectories();
  void testProfilesForProvider();
  void testProfilePersistence();
  void testHibernationPreservesProfileData();
  void testProfilesArePersistent();
  void testSameAccountResolvesSameStorage();
  void testDiskCacheConfiguration();
  void testCacheFailureDegradesGracefully();
  void testCookiePersistenceAndIsolation();
};

void TestProfileIsolation::initTestCase() {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QStandardPaths::setTestModeEnabled(true);
}

void TestProfileIsolation::testSeparateProfileInstances() {
  ProfileManager* pm = ProfileManager::instance();

  Profile* profileA = pm->getOrCreateProfile("deepseek", "account-a");
  Profile* profileB = pm->getOrCreateProfile("deepseek", "account-b");

  QVERIFY(profileA != nullptr);
  QVERIFY(profileB != nullptr);
  QVERIFY(profileA != profileB);
  QVERIFY(profileA->webEngineProfile() != profileB->webEngineProfile());
  QCOMPARE(profileA->accountId(), QString("account-a"));
  QCOMPARE(profileB->accountId(), QString("account-b"));
}

void TestProfileIsolation::testSeparateProfileDirectories() {
  ProfileManager* pm = ProfileManager::instance();

  Profile* profileA = pm->getOrCreateProfile("qwen", "work");
  Profile* profileB = pm->getOrCreateProfile("qwen", "personal");

  QVERIFY(profileA->path() != profileB->path());
  QVERIFY(QDir(profileA->path()).exists());
  QVERIFY(QDir(profileB->path()).exists());
}

void TestProfileIsolation::testProfilesForProvider() {
  ProfileManager* pm = ProfileManager::instance();

  pm->getOrCreateProfile("claude", "alpha");
  pm->getOrCreateProfile("claude", "beta");
  pm->getOrCreateProfile("claude", "gamma");

  QList<Profile*> claudeProfiles = pm->profilesForProvider("claude");
  QCOMPARE(claudeProfiles.size(), 3);

  QList<Profile*> otherProfiles = pm->profilesForProvider("perplexity");
  QCOMPARE(otherProfiles.size(), 0);

  for (Profile* p : claudeProfiles) {
    QCOMPARE(p->providerId(), QString("claude"));
  }
}

void TestProfileIsolation::testProfilePersistence() {
  ProfileManager* pm = ProfileManager::instance();

  Profile* profile = pm->createProfile("gemini", "research-account");
  QVERIFY(profile != nullptr);
  QCOMPARE(profile->name(), QString("research-account"));

  SettingsManager* settings = SettingsManager::instance();
  QString fullId = profile->id();
  QCOMPARE(settings->profileName(fullId), QString("research-account"));

  // Verify profile can be retrieved (cached by ProfileManager)
  Profile* retrieved = pm->getOrCreateProfile("gemini", profile->accountId());
  QVERIFY(retrieved == profile);
}

void TestProfileIsolation::testHibernationPreservesProfileData() {
  // Hibernating a tab destroys the QWebEnginePage but keeps the QWebEngineProfile
  ProfileManager* pm = ProfileManager::instance();
  Profile* profile = pm->getOrCreateProfile("kimi", "default");

  QWebEngineProfile* webProfile = profile->webEngineProfile();
  QVERIFY(webProfile != nullptr);

  // Verify the profile is reference-counted and not destroyed by hibernation
  profile->ref();
  QVERIFY(profile->refCount() > 0);

  profile->deref();
  // Profile should still exist (owned by ProfileManager)
  QVERIFY(profile->webEngineProfile() != nullptr);
  QVERIFY(profile->isLive());
}

void TestProfileIsolation::testProfilesArePersistent() {
  ProfileManager* pm = ProfileManager::instance();
  Profile* profile = pm->getOrCreateProfile("chatgpt", "persistent");
  QVERIFY(profile != nullptr);

  QWebEngineProfile* webProfile = profile->webEngineProfile();
  QVERIFY(webProfile != nullptr);
  QVERIFY2(!webProfile->isOffTheRecord(), "Browser profiles must not be off-the-record");
  QCOMPARE(webProfile->persistentCookiesPolicy(),
           QWebEngineProfile::ForcePersistentCookies);
  QCOMPARE(webProfile->persistentPermissionsPolicy(),
           QWebEngineProfile::PersistentPermissionsPolicy::StoreOnDisk);
  QVERIFY(webProfile->persistentStoragePath().startsWith(profile->path()));
  QVERIFY(webProfile->cachePath().startsWith(profile->path()));
  QVERIFY(webProfile->persistentStoragePath() != webProfile->cachePath());
  QVERIFY(QDir(webProfile->persistentStoragePath()).exists());
  QVERIFY(QDir(webProfile->cachePath()).exists());
  const QFileDevice::Permissions perms = QFileInfo(profile->path()).permissions();
  QVERIFY(perms & QFileDevice::ReadOwner);
  QVERIFY(perms & QFileDevice::WriteOwner);
  QVERIFY(!(perms & QFileDevice::ReadOther));
}

void TestProfileIsolation::testSameAccountResolvesSameStorage() {
  ProfileManager* pm = ProfileManager::instance();
  Profile* first = pm->getOrCreateProfile("qwen", "same-account");
  Profile* second = pm->getOrCreateProfile("qwen", "same-account");
  QCOMPARE(first, second);
  QCOMPARE(first->webEngineProfile(), second->webEngineProfile());
  QCOMPARE(first->webEngineProfile()->persistentStoragePath(),
           second->webEngineProfile()->persistentStoragePath());

  Profile* resolved = pm->resolveProfile("qwen", "same-account");
  QCOMPARE(resolved, first);

  Profile* otherAccount = pm->getOrCreateProfile("qwen", "other-account");
  QVERIFY(otherAccount->webEngineProfile() != first->webEngineProfile());
  QVERIFY(otherAccount->webEngineProfile()->persistentStoragePath() !=
          first->webEngineProfile()->persistentStoragePath());
  QVERIFY(otherAccount->webEngineProfile()->cachePath() !=
          first->webEngineProfile()->cachePath());
}

void TestProfileIsolation::testDiskCacheConfiguration() {
  ProfileManager* pm = ProfileManager::instance();
  Profile* profile = pm->getOrCreateProfile("deepseek", "cache-config");
  QVERIFY(profile != nullptr);

  QWebEngineProfile* webProfile = profile->webEngineProfile();
  QVERIFY(webProfile != nullptr);
  QCOMPARE(webProfile->httpCacheType(), QWebEngineProfile::DiskHttpCache);
  QVERIFY(webProfile->httpCacheMaximumSize() > 0);
  QVERIFY(webProfile->httpCacheMaximumSize() <= 100 * 1024 * 1024);

  LocalTestServer server;
  QVERIFY(server.start());
  {
    QWebEnginePage page(webProfile);
    QVERIFY(loadUrlAndWait(&page, server.url("/with-asset")));
    QCOMPARE(server.assetRequestCount, 1);
  }

  // Release and recreate profile to verify disk cache survives restart and serves /asset.js.
  profile->releaseWebEngineProfile();
  QWebEngineProfile* reloadedProfile = profile->webEngineProfile();
  QVERIFY(reloadedProfile != nullptr);
  {
    QWebEnginePage page(reloadedProfile);
    QVERIFY(loadUrlAndWait(&page, server.url("/with-asset")));
    QCOMPARE(server.assetRequestCount, 1);
  }
  profile->releaseWebEngineProfile();
}

void TestProfileIsolation::testCacheFailureDegradesGracefully() {
  ProfileManager* pm = ProfileManager::instance();
  Profile* profile = pm->getOrCreateProfile("glm", "broken-cache");
  QVERIFY(profile != nullptr);
  profile->releaseWebEngineProfile();

  const QString cachePath = profile->path() + "/cache";
  QDir(cachePath).removeRecursively();
  QFile blocker(cachePath);
  QVERIFY(blocker.open(QIODevice::WriteOnly | QIODevice::Truncate));
  blocker.write("not a directory");
  blocker.close();

  QWebEngineProfile* webProfile = profile->webEngineProfile();
  QVERIFY(webProfile != nullptr);
  QCOMPARE(webProfile->httpCacheType(), QWebEngineProfile::MemoryHttpCache);

  LocalTestServer server;
  QVERIFY(server.start());
  {
    QWebEnginePage page(webProfile);
    QVERIFY(loadUrlAndWait(&page, server.url("/fallback")));
  }

  profile->releaseWebEngineProfile();
  QFile::remove(cachePath);
}

void TestProfileIsolation::testCookiePersistenceAndIsolation() {
  LocalTestServer server;
  QVERIFY(server.start());

  ProfileManager* pm = ProfileManager::instance();
  Profile* profileA = pm->getOrCreateProfile("claude", "acct-a");
  Profile* profileB = pm->getOrCreateProfile("claude", "acct-b");
  QVERIFY(profileA != nullptr);
  QVERIFY(profileB != nullptr);

  QWebEngineProfile* webProfileA = profileA->webEngineProfile();
  QWebEngineProfile* webProfileB = profileB->webEngineProfile();
  QVERIFY(webProfileA != nullptr);
  QVERIFY(webProfileB != nullptr);

  {
    QWebEnginePage pageA(webProfileA);
    QVERIFY(loadUrlAndWait(&pageA, server.url("/set-cookie?val=alpha123")));
  }

  // Account A must send its own cookie on subsequent requests.
  server.receivedCookieHeaders.clear();
  {
    QWebEnginePage pageA(webProfileA);
    QVERIFY(loadUrlAndWait(&pageA, server.url("/check")));
  }
  QVERIFY(!server.receivedCookieHeaders.isEmpty());
  QVERIFY(server.receivedCookieHeaders.last().contains("multai_test=alpha123"));

  // Account B must not see Account A's cookie.
  server.receivedCookieHeaders.clear();
  {
    QWebEnginePage pageB(webProfileB);
    QVERIFY(loadUrlAndWait(&pageB, server.url("/check")));
  }
  QVERIFY(!server.receivedCookieHeaders.isEmpty());
  QVERIFY(!server.receivedCookieHeaders.last().contains("alpha123"));

  // ForcePersistentCookies must write the cookie into Account A's persistent
  // storage and nowhere else, which is what a process restart reloads.
  QTRY_VERIFY_WITH_TIMEOUT(
      persistedCookieCount(webProfileA->persistentStoragePath()) >= 1, 5000);
  QCOMPARE(persistedCookieCount(webProfileB->persistentStoragePath()), 0);

  profileA->releaseWebEngineProfile();
  profileB->releaseWebEngineProfile();
}

QTEST_MAIN(TestProfileIsolation)
#include "test_profile_isolation.moc"
