#include "memory/measurements.h"
#include <QJsonDocument>
#include <cstdio>

// Keep these checks active in Release and independent of the running kernel.
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return 1; } } while (false)

int main()
{
    using namespace Measurements;
    const auto psi = memoryPressure(
        "full total=0 avg10=0.00 avg60=1 avg300=0.02\n"
        "some\tavg300=100.00  avg60=8.07 total=9007199254740993 avg10=10.10 other=private\n");
    const auto some = psi["some"].toObject();
    CHECK(some["avg10Percent"].toDouble() == 10.1);
    CHECK(some["avg60Percent"].toDouble() == 8.07);
    CHECK(some["avg300Percent"].toDouble() == 100);
    CHECK(some["totalUs"].toInteger() == 9007199254740993LL);
    CHECK(psi["full"].toObject()["totalUs"].toInteger(-1) == 0);
    CHECK(psi["full"].toObject()["avg10Percent"].toDouble(-1) == 0);
    CHECK(!QJsonDocument(psi).toJson().contains("private"));
    const auto missing = memoryPressure({});
    for (auto kind : {"some","full"}) {
        const auto fields = missing[kind].toObject();
        CHECK(fields.size() == 4);
        for (const auto &field : fields) CHECK(field.isNull());
    }
    const auto partial = memoryPressure("some avg10=1 avg10=2 avg60=3.41 total=7");
    CHECK(partial["some"].toObject()["avg10Percent"].isNull());
    CHECK(partial["some"].toObject()["avg60Percent"].toDouble() == 3.41);
    CHECK(partial["some"].toObject()["avg300Percent"].isNull());
    CHECK(partial["full"].toObject()["totalUs"].isNull());
    CHECK(memoryPressure("full total=1\nfull total=2")["full"].toObject()["totalUs"].isNull());
    for (const QByteArray bad : {"nan","inf","-1","+1","101","100.1","1e1","2..0","1.","1,2","9%",""}) {
        const auto row = memoryPressure("some avg10="+bad)["some"].toObject();
        CHECK(row["avg10Percent"].isNull());
    }

    const auto swap = swapActivity("pswpout 4294967297\nother private\npswpin_extra 16\npswpin\t0");
    CHECK(swap["pagesInTotal"].toInteger(-1) == 0);
    CHECK(swap["pagesOutTotal"].toInteger() == 4294967297LL);
    CHECK(swap.size() == 2);
    CHECK(swapActivity({})["pagesInTotal"].isNull());
    CHECK(swapActivity("pswpout 1\npswpout 2")["pagesOutTotal"].isNull());
    for (const QByteArray bad : {"-1","+2","1.5","42 pages","9223372036854775808",""}) {
        CHECK(swapActivity("pswpin "+bad)["pagesInTotal"].isNull());
        CHECK(memoryPressure("some total="+bad)["some"].toObject()["totalUs"].isNull());
    }
    return 0;
}
