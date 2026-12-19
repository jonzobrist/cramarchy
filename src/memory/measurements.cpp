#include "measurements.h"
#include <utility>

namespace {
bool digits(const QByteArray &value)
{
    if (value.isEmpty()) return false;
    for (char c : value)
        if (c < '0' || c > '9') return false;
    return true;
}

QJsonValue counter(const QByteArray &value)
{
    if (!digits(value)) return {};
    bool ok = false;
    const auto count = value.toLongLong(&ok);
    return ok ? QJsonValue(count) : QJsonValue();
}

QJsonValue percentage(const QByteArray &value)
{
    const auto parts = value.split('.');
    if (parts.size() > 2 || !digits(parts.first()) || !digits(parts.last())) return {};
    bool ok = false;
    const double number = value.toDouble(&ok);
    return ok && number >= 0 && number <= 100 ? QJsonValue(number) : QJsonValue();
}

// Accept future kernel fields and arbitrary ordering. A duplicate key is
// ambiguous even if one of the two values looks well formed.
QByteArray uniqueValue(const QList<QByteArray> &entries, const QByteArray &key)
{
    QByteArray result;
    bool seen = false;
    for (const auto &entry : entries) {
        if (!entry.startsWith(key)) continue;
        if (seen) return {};
        seen = true;
        result = entry.mid(key.size());
    }
    return result;
}

QList<QByteArray> lines(const QByteArray &text)
{
    auto rows = text.split('\n');
    for (auto &row : rows) row = row.simplified();
    return rows;
}
}

QJsonObject Measurements::memoryPressure(const QByteArray &psi)
{
    const auto rows = lines(psi);
    const auto sample = [&](const QByteArray &kind) {
        auto fields = uniqueValue(rows,kind + ' ').split(' ');
        // A bare token could be the second half of a broken numeric value.
        for (const auto &field : std::as_const(fields)) {
            if (field.indexOf('=') <= 0) {
                fields.clear();
                break;
            }
        }
        return QJsonObject{
            {"avg10Percent", percentage(uniqueValue(fields,"avg10="))},
            {"avg60Percent", percentage(uniqueValue(fields,"avg60="))},
            {"avg300Percent", percentage(uniqueValue(fields,"avg300="))},
            {"totalUs", counter(uniqueValue(fields,"total="))}
        };
    };
    return {{"some",sample("some")},{"full",sample("full")}};
}

QJsonObject Measurements::swapActivity(const QByteArray &vmstat)
{
    const auto rows = lines(vmstat);
    return {{"pagesInTotal",counter(uniqueValue(rows,"pswpin "))},
            {"pagesOutTotal",counter(uniqueValue(rows,"pswpout "))}};
}
