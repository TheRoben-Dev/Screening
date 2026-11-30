#include "Updater.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

Updater &Updater::instance()
{
    static Updater updater;
    return updater;
}

Updater::Updater()
{
    m_timer.setInterval(24 * 60 * 60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, [this] { check(false); });
}

bool Updater::isPackaged()
{
    if (qEnvironmentVariableIsSet("SCREENING_PACKAGED"))
        return qEnvironmentVariable("SCREENING_PACKAGED") != QLatin1String("0");
    return QFile::exists(QStringLiteral(SCREENING_DATADIR "/screening/packaged"))
        || QFile::exists(QStringLiteral("/usr/share/screening/packaged"));
}

bool Updater::isNewer(const QString &candidate, const QString &current)
{
    auto parts = [](const QString &version) {
        QList<int> numbers;
        QString v = version.startsWith(u'v') ? version.mid(1) : version;
        for (const QString &part : v.split(u'.')) {
            int digits = 0;
            while (digits < part.size() && part.at(digits).isDigit())
                ++digits;
            numbers << part.left(digits).toInt();
        }
        return numbers;
    };
    QList<int> a = parts(candidate), b = parts(current);
    const int count = std::max(a.size(), b.size());
    while (a.size() < count) a << 0;
    while (b.size() < count) b << 0;
    return std::lexicographical_compare(b.begin(), b.end(), a.begin(), a.end());
}

void Updater::setState(State state)
{
    m_state = state;
    emit stateChanged();
}

void Updater::startAutomaticChecks()
{
    if (isPackaged())
        return;
    m_timer.start();
    // Not right at login, when the network may not be up yet.
    QTimer::singleShot(60 * 1000, this, [this] { check(false); });
}

void Updater::stopAutomaticChecks() { m_timer.stop(); }

void Updater::check(bool userInitiated)
{
    if (isPackaged() || m_state == State::Checking)
        return;
    if (!m_network)
        m_network = new QNetworkAccessManager(this);
    setState(State::Checking);

    QNetworkRequest request(QUrl(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(repository())));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("User-Agent", "Screening/" SCREENING_VERSION " (Linux)");
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, userInitiated] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 404) { // No release published yet.
            setState(State::UpToDate);
            if (userInitiated) emit upToDate();
            return;
        }
        if (reply->error() != QNetworkReply::NoError || status != 200) {
            setState(State::Failed);
            if (userInitiated) emit failed(reply->errorString());
            return;
        }
        const QJsonObject release = QJsonDocument::fromJson(reply->readAll()).object();
        const QString tag = release.value(QStringLiteral("tag_name")).toString();
        if (release.value(QStringLiteral("draft")).toBool() || release.value(QStringLiteral("prerelease")).toBool()
            || !isNewer(tag, currentVersion())) {
            setState(State::UpToDate);
            if (userInitiated) emit upToDate();
            return;
        }
        m_availableVersion = tag.startsWith(u'v') ? tag.mid(1) : tag;
        m_releasePage = QUrl(release.value(QStringLiteral("html_url")).toString());
        setState(State::Available);
        emit updateAvailable(m_availableVersion, m_releasePage, userInitiated);
    });
}
