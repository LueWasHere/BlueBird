import assembler
import lexer
import parser


def main(file):
    tokens = lexer.main(file)
    abs_syntax_tree = parser.main(tokens)
    assembler.main(abs_syntax_tree)