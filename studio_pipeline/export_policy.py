"""Export the validated ONNX actor for the editor's fixed-shape CPU evaluator."""
import argparse
from pathlib import Path

import numpy as np
import onnx
from onnx import numpy_helper


def parameters(path):
    model = onnx.load(path, load_external_data=False)
    onnx.checker.check_model(model)
    if [node.op_type for node in model.graph.node] != ["Gemm", "Tanh", "Gemm"]:
        raise ValueError("Expected the jump actor architecture")
    arrays = {a.name: numpy_helper.to_array(a) for a in model.graph.initializer}
    values = []
    for name, shape in [("0.weight",(24,6)),("0.bias",(24,)),("2.weight",(1,24)),("2.bias",(1,))]:
        data = arrays[name]
        if data.shape != shape or data.dtype != np.float32 or not np.isfinite(data).all() or np.abs(data).max()>100:
            raise ValueError(f"Unexpected actor tensor {name}")
        values.extend(format(float(v), ".9e") for v in data.ravel())
    return values


def write_policy(path, destination):
    values = parameters(path)
    destination.write_text("MTBJUMP1\n"+"\n".join(values)+"\n", encoding="ascii")


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("model", type=Path)
    parser.add_argument("header",type=Path)
    args=parser.parse_args()
    values=parameters(args.model)
    body="\n".join("    "+"".join(v+"f, " for v in values[i:i+6]).rstrip() for i in range(0,len(values),6))
    args.header.write_text("// Generated from jump.onnx by export_policy.py\n"+body+"\n",encoding="ascii")
