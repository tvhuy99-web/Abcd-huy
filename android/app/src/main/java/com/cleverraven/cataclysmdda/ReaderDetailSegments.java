package com.cleverraven.cataclysmdda;

import java.util.ArrayList;
import java.util.List;
import java.util.regex.Pattern;

/**
 * Splits long on-demand detail descriptions (items, recipes, constructions,
 * missions, world tiles, combat reports, hub entries, etc.) into short,
 * individually focusable lines so blind users can swipe through and remember
 * one fact at a time instead of listening to a single continuous paragraph.
 */
final class ReaderDetailSegments {
    static final int LONG_LINE_THRESHOLD = 160;
    static final int LONG_SENTENCE_THRESHOLD = 180;
    private static final int SHORT_FRAGMENT_THRESHOLD = 24;

    private static final Pattern DECORATIVE_LINE = Pattern.compile(
            "^[\\s\\-=*_~─═•·+|\\\\/]+$");
    private static final Pattern SENTENCE_SPLIT = Pattern.compile(
            "(?<=[.!?…])\\s+");
    private static final Pattern CLAUSE_SPLIT = Pattern.compile(
            "(?<=[;:])\\s+");

    private ReaderDetailSegments() { }

    static List<String> split(String rawText) {
        List<String> result = new ArrayList<>();
        if (rawText == null || rawText.trim().isEmpty()) {
            return result;
        }
        String cleaned = ReaderSpokenText.clean(rawText);
        if (cleaned.trim().isEmpty()) {
            return result;
        }
        for (String rawLine : cleaned.split("\\r?\\n")) {
            String line = rawLine.trim();
            if (line.isEmpty() || DECORATIVE_LINE.matcher(line).matches()) {
                continue;
            }
            if (line.length() <= LONG_LINE_THRESHOLD) {
                appendUnique(result, line);
                continue;
            }
            List<String> pieces = splitLongLine(line);
            for (String piece : pieces) {
                appendUnique(result, piece);
            }
        }
        return result;
    }

    private static List<String> splitLongLine(String line) {
        List<String> sentences = new ArrayList<>();
        for (String part : SENTENCE_SPLIT.split(line)) {
            String trimmed = part.trim();
            if (trimmed.isEmpty()) {
                continue;
            }
            if (trimmed.length() > LONG_SENTENCE_THRESHOLD) {
                for (String clause : CLAUSE_SPLIT.split(trimmed)) {
                    String c = clause.trim();
                    if (!c.isEmpty()) {
                        sentences.add(c);
                    }
                }
            } else {
                sentences.add(trimmed);
            }
        }
        if (sentences.size() <= 1) {
            return sentences;
        }
        List<String> merged = new ArrayList<>();
        for (String sentence : sentences) {
            if (!merged.isEmpty()
                    && sentence.length() < SHORT_FRAGMENT_THRESHOLD
                    && merged.get(merged.size() - 1).length() + 1 + sentence.length()
                            <= LONG_LINE_THRESHOLD) {
                int last = merged.size() - 1;
                merged.set(last, merged.get(last) + " " + sentence);
            } else {
                merged.add(sentence);
            }
        }
        return merged;
    }

    private static void appendUnique(List<String> list, String item) {
        if (item.isEmpty()) {
            return;
        }
        if (!list.isEmpty() && list.get(list.size() - 1).equals(item)) {
            return;
        }
        list.add(item);
    }
}
