#ifndef TEXTMATCH_H
#define TEXTMATCH_H

#include <QString>

// Metadata normalization and fuzzy comparison for online cover lookups. Pure functions, no I/O.
class TextMatch {
public:
  // Strips "(feat. X)", "(Remastered 2021)", "- Live" suffixes etc., folds unicode punctuation,
  // collapses whitespace. Falls back to the trimmed input if stripping would leave nothing.
  static QString normalizeTitle(const QString &raw);
  // Same pipeline without title-decoration stripping.
  static QString normalizeArtist(const QString &raw);
  // First artist of "A feat. B" / "A & B" / "A; B" / "A, B".
  static QString primaryArtist(const QString &artist);
  // 0..1; max of Levenshtein ratio, token-reorder ratio and a subset bonus.
  static double similarity(const QString &a, const QString &b);
};

#endif // TEXTMATCH_H
