-- :checkhealth studium
local M = {}

function M.check()
  local h = vim.health
  local start, ok, warn, erro = h.start or h.report_start, h.ok or h.report_ok, h.warn or h.report_warn, h.error or h.report_error
  start('studium')
  local programa = vim.env.STUDIUM_BIN or vim.g.studium_programa or 'studium'
  if vim.fn.executable(programa) == 0 then
    erro('programa não encontrado: ' .. programa, { 'Instale com install.sh e confira se ~/.local/bin está no PATH.' })
    return
  end
  ok(vim.trim(vim.fn.system({ programa, '--version' })) .. ' em ' .. vim.fn.exepath(programa))
  if vim.b.studium_projeto then
    ok('projeto deste arquivo: ' .. vim.b.studium_projeto)
  elseif vim.b.studium_diario then
    ok('entrada do diário pessoal (Diarium), fora dos projetos')
  else
    warn('o arquivo atual não pertence a um projeto do Studium; os comandos ficam inativos nele')
  end
end

return M
