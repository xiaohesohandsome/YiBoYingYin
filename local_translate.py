import sys
import json
import os

if sys.stdout.encoding != 'utf-8':
    sys.stdout.reconfigure(encoding='utf-8')
if sys.stdin.encoding != 'utf-8':
    sys.stdin.reconfigure(encoding='utf-8')

def main():
    model_dir = sys.argv[1] if len(sys.argv) > 1 else None
    if not model_dir or not os.path.isdir(model_dir):
        send_response({"type": "error", "message": "Usage: local_translate.py <model_dir>"})
        sys.exit(1)

    try:
        import ctranslate2
        import sentencepiece as spm

        sp_src = spm.SentencePieceProcessor()
        sp_src.Load(os.path.join(model_dir, "source.spm"))
        sp_tgt = spm.SentencePieceProcessor()
        sp_tgt.Load(os.path.join(model_dir, "target.spm"))

        translator = ctranslate2.Translator(model_dir, device="cpu")

        send_response({"type": "ready"})

        for line in sys.stdin:
            line = line.strip()
            if not line:
                continue

            try:
                req = json.loads(line)
            except json.JSONDecodeError:
                send_response({"type": "error", "message": "Invalid JSON"})
                continue

            req_type = req.get("type", "")

            if req_type == "translate":
                handle_translate(req, translator, sp_src, sp_tgt)
            elif req_type == "translate_batch":
                handle_translate_batch(req, translator, sp_src, sp_tgt)
            elif req_type == "quit":
                send_response({"type": "bye"})
                break
            else:
                send_response({"type": "error", "message": f"Unknown type: {req_type}"})

    except Exception as e:
        send_response({"type": "error", "message": str(e)})
        sys.exit(1)


def handle_translate(req, translator, sp_src, sp_tgt):
    text = req.get("text", "")
    if not text:
        send_response({"type": "result", "id": req.get("id", 0), "translation": ""})
        return

    tokens = sp_src.Encode(text, out_type=str)
    result = translator.translate_batch(
        [tokens],
        beam_size=1,
        repetition_penalty=3.0,
        no_repeat_ngram_size=4,
        max_decoding_length=256
    )
    output = sp_tgt.Decode(result[0].hypotheses[0])

    send_response({
        "type": "result",
        "id": req.get("id", 0),
        "translation": output
    })


def handle_translate_batch(req, translator, sp_src, sp_tgt):
    texts = req.get("texts", [])
    if not texts:
        send_response({"type": "batch_result", "id": req.get("id", 0), "translations": []})
        return

    batch_tokens = [sp_src.Encode(t, out_type=str) for t in texts]
    results = translator.translate_batch(
        batch_tokens,
        beam_size=1,
        repetition_penalty=3.0,
        no_repeat_ngram_size=4,
        max_decoding_length=256
    )

    translations = [sp_tgt.Decode(r.hypotheses[0]) for r in results]

    send_response({
        "type": "batch_result",
        "id": req.get("id", 0),
        "translations": translations
    })


def send_response(obj):
    sys.stdout.write(json.dumps(obj, ensure_ascii=False) + "\n")
    sys.stdout.flush()


if __name__ == "__main__":
    main()
