"""index.src.html の盤面画像プレースホルダに assets/dial_6s_240.png を埋め込み、単体で動く index.html を生成する。"""
import base64, pathlib
here = pathlib.Path(__file__).parent
b64 = base64.b64encode((here.parent / "assets" / "dial_6s_240.png").read_bytes()).decode()
src = (here / "index.src.html").read_text(encoding="utf-8")
(here / "index.html").write_text(src.replace("__FACE_DATA_URI__", "data:image/png;base64," + b64), encoding="utf-8")
print("built", here / "index.html")
