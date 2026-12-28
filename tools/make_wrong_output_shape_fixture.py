"""Gerador do fixture D7: modelo ONNX valido com forma de saida ERRADA.

Gera ``tests/data/beat_this_wrong_output_shape.onnx`` — um modelo valido
(carrega numa sessao ORT e passa a validacao de assinatura: entrada
``input_spectrogram`` [1,-1,128]; saidas ``beat``/``downbeat`` de rank 2),
mas com saidas [1, 1] em vez de [1, T]. E o caso malformado do achado D7
(plano de correcoes 2026-12-28, Onda 3): ``ort_bridge_run_chunk`` copiava
``totalChunk`` floats de um tensor de 1 elemento (leitura fora do limite)
sem validar o tensor real depois do Run.

Grafo (opset 18):
    input_spectrogram [1, T, 128]
        -> ReduceMean(axes=[1, 2], keepdims=1)  -> [1, 1, 1]
        -> Reshape([1, 1])                      -> "beat"   [1, 1]
        -> Identity                             -> "downbeat" [1, 1]

Toolchain fixado: onnx==1.23.2 (mesmo pin da toolchain de exportacao,
tools/requirements-beat_this.txt). O sha256 e o tamanho do artefacto
gerado ficam pinados em tests/test_beat_this_feature.cpp — se o gerador
mudar, atualizar os pinos.

Uso:  python tools/make_wrong_output_shape_fixture.py [saida.onnx]
"""
import hashlib
import sys

import numpy as np
import onnx
from onnx import helper, numpy_helper, TensorProto


def build() -> onnx.ModelProto:
    x = helper.make_tensor_value_info(
        "input_spectrogram", TensorProto.FLOAT, [1, None, 128])

    reduce_axes = numpy_helper.from_array(
        np.array([1, 2], dtype=np.int64), name="reduce_axes")
    reshape_shape = numpy_helper.from_array(
        np.array([1, 1], dtype=np.int64), name="reshape_shape")

    nodes = [
        helper.make_node("ReduceMean", ["input_spectrogram", "reduce_axes"],
                         ["reduced"], keepdims=1),
        helper.make_node("Reshape", ["reduced", "reshape_shape"], ["beat"]),
        helper.make_node("Identity", ["beat"], ["downbeat"]),
    ]

    beat = helper.make_tensor_value_info("beat", TensorProto.FLOAT, [1, 1])
    downbeat = helper.make_tensor_value_info("downbeat", TensorProto.FLOAT, [1, 1])

    graph = helper.make_graph(
        nodes, "d7_wrong_output_shape_test", [x], [beat, downbeat],
        initializer=[reduce_axes, reshape_shape])

    model = helper.make_model(graph,
                              opset_imports=[helper.make_opsetid("", 18)])
    onnx.checker.check_model(model)
    return model


def main() -> int:
    out = (sys.argv[1] if len(sys.argv) > 1
           else "tests/data/beat_this_wrong_output_shape.onnx")
    model = build()
    onnx.save(model, out)

    with open(out, "rb") as f:
        data = f.read()

    print("fixture:", out)
    print("sha256:", hashlib.sha256(data).hexdigest())
    print("size_bytes:", len(data))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())