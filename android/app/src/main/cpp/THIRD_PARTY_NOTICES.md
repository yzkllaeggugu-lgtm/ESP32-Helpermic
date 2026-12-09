# Offline speech recognition

The app links **whisper.cpp v1.8.2** at commit
`4979e04f5dcaccb36057e059bbaed8a2f5288315`, including its bundled ggml CPU backend.

Source: <https://github.com/ggml-org/whisper.cpp/tree/4979e04f5dcaccb36057e059bbaed8a2f5288315>

## whisper.cpp and ggml — MIT License

Copyright (c) 2023-2024 The ggml authors

Portions of the ggml CPU operations: Copyright (c) 2023 Jeffrey Quesnelle and Bowen Peng.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Whisper models

The optional multilingual Tiny Q5_1, Base Q5_1 and Small Q5_1 models are conversions of
OpenAI Whisper weights, distributed under the MIT license. They are downloaded
separately, from a fixed revision of the whisper.cpp author's model repository:

<https://huggingface.co/ggerganov/whisper.cpp/tree/c521a4b02f422512d734391fdf08bb08c0862f68>

OpenAI Whisper: <https://github.com/openai/whisper>

Copyright (c) 2022 OpenAI

The MIT license terms above apply. Model files are checked against the exact
SHA-256 hashes published in their Git LFS pointers before they are installed.

This application uses its own whisper.cpp integration. It does not include or
call Telegram, Telegram's TinyASR engine, or the user's keyboard recognizer.
