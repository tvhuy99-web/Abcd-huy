package com.cleverraven.cataclysmdda;

import java.util.List;

public final class ReaderDetailSegmentsTest {
    private static int passed;

    private static void check(boolean condition, String message) {
        if (!condition) {
            throw new AssertionError("FAILED: " + message);
        }
        passed++;
    }

    public static void main(String[] args) {
        check(ReaderDetailSegments.split(null).isEmpty(), "null returns empty");
        check(ReaderDetailSegments.split("   \n\t  ").isEmpty(), "blank returns empty");

        String itemInfo = "<color_white>Dao găm chiến đấu</color>\n"
                + "---\n"
                + "Trọng lượng: 0.45 kg\n"
                + "Thể tích: 0.25 L\n"
                + "###  ####\n"
                + "Sát thương đâm: 18\n"
                + "Sát thương cắt: 12\n";
        List<String> itemRows = ReaderDetailSegments.split(itemInfo);
        check(itemRows.size() == 5, "item info split into 5 clean focus rows, got " + itemRows.size());
        check("Dao găm chiến đấu".equals(itemRows.get(0)), "strips color tags on title");
        check("Trọng lượng: 0.45 kg".equals(itemRows.get(1)), "preserves weight row");
        check("Sát thương đâm: 18".equals(itemRows.get(3)), "skips ASCII armor silhouette & separator");

        String longParagraph = "Đây là một chiếc áo khoác chống đạn cũ từng thuộc về lực lượng tuần tra thành phố trước ngày tận thế. "
                + "Các tấm gốm bên trong vẫn còn khá nguyên vẹn và có thể chịu được nhiều phát bắn từ súng ngắn tầm gần. "
                + "Tuy nhiên lớp vải ngoài đã bị rách ở vai trái nên khả năng chống nước và giữ ấm bị giảm đáng kể.";
        List<String> paraRows = ReaderDetailSegments.split(longParagraph);
        check(paraRows.size() == 3, "long paragraph split into 3 sentence focus rows, got " + paraRows.size());
        check(paraRows.get(0).contains("lực lượng tuần tra"), "first sentence preserved");
        check(paraRows.get(2).contains("khả năng chống nước"), "third sentence preserved");

        String duplicateLines = "Chi tiết.\nChi tiết.\nKhác.";
        List<String> dedupRows = ReaderDetailSegments.split(duplicateLines);
        check(dedupRows.size() == 2, "consecutive duplicates collapsed");

        System.out.println("ReaderDetailSegmentsTest: " + passed + " assertions passed");
    }
}
