"""Pinned multilingual whisper.cpp weights. No user-supplied download URLs."""

REVISION="5359861c739e955e79d9a303bcbc70fb988958b1"
SOURCE="https://huggingface.co/ggerganov/whisper.cpp/resolve/"+REVISION+"/"

# In preference order for a fresh installation with several local files.
# label, file name, exact file length, SHA-256
MODELS={
    "turbo": ("Large v3 Turbo · Q5", "ggml-large-v3-turbo-q5_0.bin", 574041195,
              "394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2"),
    "small": ("Small · Q5", "ggml-small-q5_1.bin", 190085487,
              "ae85e4a935d7a567bd102fe55afc16bb595bdb618e11b2fc7591bc08120411bb"),
    "base": ("Base", "ggml-base.bin", 147951465,
             "60ed5bc3dd14eea856493d334349b405782ddcaf0028d4b5df4088345fba2efe"),
}
