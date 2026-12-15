#pragma once

#include <QString>
#include <cstdint>
#include <cstdlib>

extern "C" {
char *cra_typed_address(const char *);
char *cra_site_search(const char *, const char *, const char *, int32_t);
char *cra_quote(const char *, const char *);
char *cra_clean_url(const char *);
char *cra_display_url(const char *);
int32_t cra_pin_opens_tab(const char *, const char *);
double cra_next_zoom(double, int32_t);
int32_t cra_archive_limit();
double cra_sidebar_width(double);
void cra_favorite_frame(int32_t, double, int32_t, double *);
void cra_tab_metrics(double *);
}

inline QString takeCoreString(char *owned)
{
    const QString result = QString::fromUtf8(owned);
    std::free(owned);
    return result;
}
