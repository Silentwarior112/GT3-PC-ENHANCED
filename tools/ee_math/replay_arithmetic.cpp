// Select the physics arithmetic before Clang folds or combines float expressions.
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/Passes/PassBuilder.h>
#if __has_include(<llvm/Plugins/PassPlugin.h>)
#include <llvm/Plugins/PassPlugin.h>
#else
#include <llvm/Passes/PassPlugin.h>
#endif

using namespace llvm;

namespace {
const char *replayOperation(Instruction &inst)
{
    if (!inst.getType()->isFloatTy())
        return nullptr;
    switch (inst.getOpcode()) {
    case Instruction::FAdd: return "gt3_replay_add";
    case Instruction::FSub: return "gt3_replay_sub";
    case Instruction::FDiv: return "gt3_replay_div";
    case Instruction::FPTrunc:
        return inst.getOperand(0)->getType()->isDoubleTy() ? "gt3_replay_to_float" : nullptr;
    case Instruction::Call: {
        auto *callee = cast<CallInst>(inst).getCalledFunction();
        if (callee && (callee->getName() == "sqrtf" || callee->getIntrinsicID() == Intrinsic::sqrt))
            return "gt3_replay_sqrt";
        break;
    }
    }
    return nullptr;
}

class ReplayArithmetic : public PassInfoMixin<ReplayArithmetic> {
public:
    PreservedAnalyses run(Module &module, ModuleAnalysisManager &)
    {
        LLVMContext &ctx = module.getContext();
        auto *byte = Type::getInt8Ty(ctx);
        GlobalVariable *active = nullptr;
        for (Function &fn : module) {
            StringRef name = fn.getName();
            if (fn.isDeclaration() || name.take_front(11) == "gt3_replay_" ||
                name.take_front(6) == "_ZN2ee")
                continue;
            Value *mode = nullptr;
            for (BasicBlock &block : fn) {
                for (Instruction &inst : make_early_inc_range(block)) {
                    const char *op = replayOperation(inst);
                    if (!op)
                        continue;
                    if (!mode) {
                        if (!active) {
                            active = cast<GlobalVariable>(module.getOrInsertGlobal("gt3_ee_replay_math", byte));
                            active->setThreadLocal(true);
                        }
                        IRBuilder<> entry(&*fn.getEntryBlock().getFirstInsertionPt());
                        mode = entry.CreateICmpNE(entry.CreateLoad(byte, active), entry.getInt8(0));
                    }
                    IRBuilder<> ir(&inst);
                    SmallVector<Value *, 3> args{mode, inst.getOperand(0)};
                    if (inst.isBinaryOp())
                        args.push_back(inst.getOperand(1));
                    inst.replaceAllUsesWith(ir.CreateCall(module.getFunction(op), args));
                    inst.eraseFromParent();
                }
            }
        }
        return active ? PreservedAnalyses::none() : PreservedAnalyses::all();
    }
};
} // namespace

extern "C" LLVM_ATTRIBUTE_WEAK PassPluginLibraryInfo llvmGetPassPluginInfo()
{
    return {LLVM_PLUGIN_API_VERSION, "GT3 replay arithmetic", "1",
            [](PassBuilder &builder) {
                builder.registerPipelineStartEPCallback([](ModulePassManager &passes, OptimizationLevel) {
                    passes.addPass(ReplayArithmetic());
                });
            }};
}
