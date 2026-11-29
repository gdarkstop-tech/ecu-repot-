// Prints the approved-face table for test/test_face_model (test_approved_bmo_faces_are_locked):
// per face, the pixels of each colour at 3x and the SH1106 lit-pixel count.
// Use ONLY after a face change has been approved:  make -C firmware/sim golden
#include <stdio.h>
#include <string.h>

#include "face_canvas.h"

using namespace robot;

struct Count : Surface {
  int w, h;
  uint32_t n[(int)Tone::kCount];
  uint32_t lit = 0;
  Count(int W, int H) : w(W), h(H) { memset(n, 0, sizeof(n)); }
  int width() const override { return w; }
  int height() const override { return h; }
  void plot(int x, int y, Tone t) override {
    n[(int)t]++;
    if (monoValue(t, x, y)) lit++;
  }
};

int main() {
  for (int e = 0; e < (int)Expression::kCount; e++) {
    FacePose p = designFor((Expression)e);
    p.phase = 1000;
    Count c(384, 192), m(128, 64);
    FacePainter(c, 3).draw(p);
    FacePainter(m).draw(p);
    printf("    {\"%s\", {", toString((Expression)e));
    for (int t = 1; t < (int)Tone::kCount; t++) printf("%s%u", t > 1 ? ", " : "", c.n[t]);
    printf("}, %u},\n", m.lit);
  }
  return 0;
}
