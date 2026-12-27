package org.example;
/** A comment with {@link Other} and @author somebody */
@Override
public final class Sample<T> extends Base implements Runnable {
    private static final long SIZE = 0x1FL + 1_000;
    char letter = '\u0041';
    public void run() throws Exception {
        String text = "one\ttwo"; // a comment
        for (int i = 0; i < 10; i++) { if (this instanceof Object) return; }
        assert null != text : true;
    }
}
