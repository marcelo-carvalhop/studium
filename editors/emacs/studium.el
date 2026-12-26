;;; studium.el --- Pesquisa acadêmica com o Studium  -*- lexical-binding: t; -*-

;; Version: 0.5.0
;; Package-Requires: ((emacs "27.1"))
;; Keywords: outlines, bib, calendar

;;; Commentary:

;; Reconhece os documentos de um projeto do Studium e liga, somente neles,
;; `studium-mode': agenda, busca, citações e registro de versões.
;; Fora de um projeto, nada muda no Emacs.
;;
;; Instalação: studium editor instala emacs
;; Nenhum arquivo seu é alterado.  Teclas: C-c s ? (veja `studium-prefix').

;;; Code:

(require 'json)
(require 'subr-x)
(require 'seq)

(defgroup studium nil
  "Pesquisa acadêmica com o Studium."
  :group 'applications
  :prefix "studium-")

(defcustom studium-program "studium"
  "Programa do Studium.  Aberto pelo painel, o Emacs usa a variável STUDIUM_BIN."
  :type 'string)

(defcustom studium-prefix "C-c s"
  "Prefixo das teclas do Studium, válido somente nos documentos de um projeto."
  :type 'string)

(defcustom studium-show-deadlines t
  "Se não for nil, mostra quanto falta ao lado de cada data em aberto."
  :type 'boolean)

(defcustom studium-use-theme t
  "Se não for nil, o Emacs aberto pelo painel usa o tema `studium'.
Um tema que você já tenha escolhido é sempre mantido."
  :type 'boolean)

(defcustom studium-keep-backups nil
  "Se não for nil, o Emacs faz as suas cópias de segurança (arquivo~) nos documentos do Studium.
Por padrão não faz: o histórico do projeto já guarda as versões, e a cópia deixada ao lado
de uma entrada do diário continuaria lá, com o texto inteiro, depois que a entrada saísse.
A gravação automática (#arquivo#) continua: o Emacs a apaga ao gravar."
  :type 'boolean)

(defvar undo-tree-auto-save-history)
(defvar studium-mode)

(defvar-local studium-project nil "Identificador do projeto deste buffer.")
(defvar-local studium-root nil "Diretório do espaço de trabalho.")
(defvar-local studium-diary nil "Não nulo quando o buffer é uma entrada do Diarium, fora dos projetos.")
(defvar-local studium--record nil "Últimos dados válidos de `studium projeto mostra'.")
(defvar-local studium--record-process nil "Consulta assíncrona dos dados da linha de modo.")
(defconst studium--record-timeout 5 "Tempo máximo, em segundos, da consulta automática.")

(defvar org-agenda-files)
(defvar org-cite-global-bibliography)
(defvar org-log-done)
(declare-function org-agenda-run-series "org-agenda" (name series))
(declare-function org-todo "org" (&optional arg))
(declare-function org-show-entry "org" ())
(declare-function term-char-mode "term" ())

;;;; Programa

(defun studium--binary ()
  "Caminho do programa."
  (let ((own (getenv "STUDIUM_BIN")))
    (if (and own (file-executable-p own)) own studium-program)))

(defun studium--call (&rest arguments)
  "Executa o studium com ARGUMENTS e devolve a saída.  Em erro, mostra o motivo."
  (unless (executable-find (studium--binary))
    (user-error "Studium: programa não encontrado; ajuste `studium-program'"))
  (let ((extra (cond (studium-project (list "-p" studium-project "--root" studium-root))
                     (studium-root (list "--root" studium-root))))
        (coding-system-for-read 'utf-8)
        (coding-system-for-write 'utf-8))
    (with-temp-buffer
      (let ((status (apply #'call-process (studium--binary) nil t nil (append arguments extra)))
            (output (string-trim (buffer-string))))
        (unless (eq status 0) (user-error "%s" output))
        output))))

(defun studium--json (&rest arguments)
  "Executa o studium com ARGUMENTS e interpreta a resposta em JSON."
  (json-parse-string (apply #'studium--call (append arguments '("--json")))
                     :object-type 'alist :array-type 'list :null-object nil :false-object nil))

;;;; Projeto

(defun studium--locate (file)
  "Devolve (RAIZ . PROJETO) quando FILE pertence a um projeto."
  (when (and file (string-match "\\`\\(.*\\)/Proiecta/\\([a-z0-9-]+\\)/" file))
    (let ((root (match-string 1 file)) (id (match-string 2 file)))
      (and (file-exists-p (expand-file-name (concat "Proiecta/" id "/project.json") root))
           (cons root id)))))

(defun studium--locate-diary (file)
  "Devolve a RAIZ do espaço de trabalho quando FILE é uma entrada do Diarium."
  (when (and file (string-match "\\`\\(.*\\)/Diarium/\\(?:[0-9]\\{4\\}/[0-9]\\{4\\}-[0-9][0-9]-[0-9][0-9][a-z0-9-]*\\|Agenda/agenda\\)\\.org\\'" file))
    (let ((root (match-string 1 file)))
      (and (file-exists-p (expand-file-name ".studium/config.json" root)) root))))

(defun studium--require-project ()
  "Garante que o buffer atual conhece o seu projeto."
  (unless studium-project
    (let ((id (getenv "STUDIUM_PROJETO")) (root (getenv "STUDIUM_HOME")))
      (if (and id root (not (string-empty-p id)))
          (setq studium-project id studium-root root)
        (user-error "Este arquivo não pertence a um projeto do Studium")))))

(defun studium-directory ()
  "Diretório do projeto deste buffer."
  (studium--require-project)
  (expand-file-name (concat "Proiecta/" studium-project "/") studium-root))

(defun studium-record ()
  "Últimos dados recebidos do projeto, sem executar comandos."
  (and studium-project studium--record))

(defun studium--cancel-record ()
  "Cancela a consulta automática deste buffer, sem esperar pelo processo."
  (let ((process studium--record-process))
    (setq studium--record-process nil)
    (when (and process (process-live-p process))
      (delete-process process))))

(defun studium--record-finished (process _event)
  "Recebe a ficha de PROCESS e libera seus recursos."
  (when (memq (process-status process) '(exit signal failed closed))
    (let ((owner (process-get process 'studium-owner))
          (output (process-buffer process))
          (errors (process-get process 'studium-errors)))
      (unwind-protect
          (when (buffer-live-p owner)
            (with-current-buffer owner
              (when (eq process studium--record-process)
                (setq studium--record-process nil)
                (when (and studium-mode
                           (eq (process-status process) 'exit)
                           (zerop (process-exit-status process))
                           (buffer-live-p output))
                  (let ((record
                         (with-current-buffer output
                           (ignore-errors
                             (json-parse-string (buffer-string)
                                                :object-type 'alist :array-type 'list
                                                :null-object nil :false-object nil)))))
                    (when (and (consp record) (assq 'id record))
                      (setq studium--record record))))
                (force-mode-line-update))))
        (when-let ((timer (process-get process 'studium-timer)))
          (cancel-timer timer))
        (when (buffer-live-p output) (kill-buffer output))
        (when (buffer-live-p errors) (kill-buffer errors))))))

(defun studium--refresh-record ()
  "Consulta os dados da linha de modo em segundo plano.
A atualização da tela nunca chama este comando; uma falha ou timeout não
impede a escrita e não provoca novas tentativas a cada tecla."
  (studium--cancel-record)
  (when (and studium-mode studium-project studium-root
             (executable-find (studium--binary)))
    (let ((owner (current-buffer))
          (output (generate-new-buffer " *studium-ficha*"))
          (errors (generate-new-buffer " *studium-ficha-erros*")))
      (condition-case nil
          (let ((process
                 (make-process
                  :name "studium-ficha" :buffer output :stderr errors
                  :command (list (studium--binary) "--root" studium-root
                                 "-p" studium-project "projeto" "mostra" "--json")
                  :connection-type 'pipe :coding 'utf-8 :noquery t
                  :sentinel #'studium--record-finished)))
            (setq studium--record-process process)
            (process-put process 'studium-owner owner)
            (process-put process 'studium-errors errors)
            (when-let ((stderr-process (get-buffer-process errors)))
              (set-process-query-on-exit-flag stderr-process nil))
            (process-put process 'studium-timer
                         (run-at-time studium--record-timeout nil
                                      (lambda ()
                                        (when (process-live-p process)
                                          (delete-process process))))))
        (error
         (when (buffer-live-p output) (kill-buffer output))
         (when (buffer-live-p errors) (kill-buffer errors)))))))

(defun studium-mode-line ()
  "Projeto e prazo, para a linha de modo."
  (if studium-diary
      " Diarium"
    (let ((days (alist-get 'days_left (studium-record))))
      (concat " " studium-project (and (integerp days) (format " %d %s" days (if (= (abs days) 1) "dia" "dias")))))))

;;;; Navegação

(defun studium--open (item)
  "Abre ITEM, um destino de `studium indice'."
  (find-file (expand-file-name (alist-get 'file item) (studium-directory)))
  (let ((line (or (alist-get 'line item) 0)))
    (when (> line 0)
      (goto-char (point-min))
      (forward-line (1- line))
      (when (derived-mode-p 'org-mode) (org-show-entry)))))

;;;###autoload
(defun studium-go ()
  "Abre um documento ou uma entrada da agenda pelo nome."
  (interactive)
  (studium--require-project)
  (let* ((items (seq-filter (lambda (i) (not (string-empty-p (or (alist-get 'file i) "")))) (studium--json "indice")))
         (table (mapcar (lambda (i) (cons (alist-get 'label i) i)) items))
         (annotate (lambda (name)
                     (let ((i (cdr (assoc name table))))
                       (concat (propertize " " 'display '(space :align-to 60))
                               (propertize (format "%-9s %s" (alist-get 'kind i) (alist-get 'detail i)) 'face 'shadow)))))
         (choice (completing-read "Studium: "
                                  (lambda (string predicate action)
                                    (if (eq action 'metadata)
                                        `(metadata (annotation-function . ,annotate) (category . studium))
                                      (complete-with-action action table string predicate)))
                                  nil t)))
    (studium--open (cdr (assoc choice table)))))

;;;###autoload
(defun studium-panel ()
  "Abre o painel.  Se foi o painel que abriu o Emacs, grava tudo e volta para ele."
  (interactive)
  (if (not (string-empty-p (or (getenv "STUDIUM_PROJETO") "")))
      (save-buffers-kill-terminal)
    (let* ((name "studium") (project studium-project)
           (buffer (get-buffer (concat "*" name "*"))))
      (if (and buffer (get-buffer-process buffer))
          (pop-to-buffer-same-window buffer)
        (require 'term)
        (when buffer (kill-buffer buffer))
        (let ((new (apply #'make-term name (studium--binary) nil (and project (list "-p" project)))))
          (with-current-buffer new
            (term-char-mode)
            (set-process-sentinel (get-buffer-process new)
                                  (lambda (process _event)
                                    (when (memq (process-status process) '(exit signal))
                                      (kill-buffer (process-buffer process))))))
          (pop-to-buffer-same-window new))))))

;;;; Documentos

(defconst studium-templates '("nota" "fichamento" "hipotese" "experimento" "texto" "revisao" "reuniao" "progresso")
  "Modelos de documento.")

;;;###autoload
(defun studium-new-document (template title)
  "Cria um documento TITLE a partir de TEMPLATE e o abre."
  (interactive (progn (studium--require-project)
                      (list (completing-read "Modelo: " studium-templates nil t nil nil "nota")
                            (read-string "Título: "))))
  (let ((output (studium--call "nota" "nova" title "--modelo" template)))
    (when (string-match "Documento criado: \\(.*\\.org\\)" output)
      (find-file (expand-file-name (match-string 1 output) (studium-directory))))))

;;;###autoload
(defun studium-search (expression)
  "Procura EXPRESSION nos documentos do projeto."
  (interactive "sBuscar no projeto: ")
  (studium--require-project)
  (let ((matches (studium--json "busca" expression)) (directory (studium-directory)))
    (if (null matches) (message "Nenhuma ocorrência de \"%s\"" expression)
      (with-current-buffer (get-buffer-create "*Studium: busca*")
        (let ((inhibit-read-only t))
          (erase-buffer)
          (setq default-directory directory)
          (insert (format "Busca: %s\n\n" expression))
          (dolist (m matches)
            (insert (format "%s:%d:%s\n" (alist-get 'relative m) (alist-get 'line m) (alist-get 'excerpt m)))))
        (grep-mode)
        (goto-char (point-min))
        (pop-to-buffer (current-buffer))))))

;;;###autoload
(defun studium-record-version (description)
  "Grava os documentos do projeto e registra uma versão com DESCRIPTION."
  (interactive "sDescrição da versão: ")
  (let ((directory (studium-directory)))
    (save-some-buffers t (lambda () (and buffer-file-name (string-prefix-p directory (file-truename buffer-file-name)))))
    (message "%s" (studium--call "versao" "registra" description))))

;;;###autoload
(defun studium-quick-capture (text)
  "Registra TEXT como post-it Notae, sem sair do buffer corrente."
  (interactive "sCaptura Notae: ")
  (studium--require-project)
  (unless (string-empty-p (string-trim text))
    (message "%s" (studium--call "notae" "captura" text "--tipo" "post-it"))))

;;;; Memoria

;;;###autoload
(defun studium-memoria-card (question answer)
  "Cria um cartão da Memoria com QUESTION e ANSWER; o arquivo aberto é a origem."
  (interactive "sMemoria, pergunta: \nsResposta: ")
  (studium--require-project)
  (unless (string-empty-p (string-trim question))
    (let ((origin (and buffer-file-name
                       (file-relative-name buffer-file-name (studium-directory)))))
      (message "%s" (apply #'studium--call "memoria" "novo" question "--resposta" answer
                           (and origin (list "--origem" origin)))))))

;;;; Agenda

;;;###autoload
(defun studium-schedule (entry)
  "Agenda ENTRY, escrita em uma linha: assunto, data e hora."
  (interactive "sAgendar (assunto 23/12 14h): ")
  (studium--require-project)
  (let ((answer (studium--call "agenda" "nova" entry)))
    (when-let ((buffer (find-buffer-visiting (expand-file-name "Agenda/agenda.org" (studium-directory)))))
      (with-current-buffer buffer (unless (buffer-modified-p) (revert-buffer t t t))))
    (message "%s" answer)))

(defun studium-org-files (&optional all)
  "Documentos Org do projeto atual ou, com ALL, de todos os projetos."
  (directory-files-recursively
   (if all (expand-file-name "Proiecta" studium-root) (studium-directory))
   "\\`[^.#].*\\.org\\'" nil
   (lambda (directory) (not (string-prefix-p "." (file-name-nondirectory directory))))))

;;;###autoload
(defun studium-agenda (all)
  "Mostra a agenda do Org para o projeto.  Com prefixo ALL, para todos os projetos."
  (interactive "P")
  (studium--require-project)
  (require 'org-agenda)
  (org-agenda-run-series
   (if all "Studium" (format "Studium: %s" studium-project))
   `(((agenda "" ((org-agenda-span 14) (org-agenda-start-day "today") (org-deadline-warning-days 30)))
      (todo "TODO" ((org-agenda-overriding-header "Em aberto"))))
     ((org-agenda-files ',(studium-org-files all))))))

(defun studium-toggle-done ()
  "Conclui ou reabre o título atual, com a data de conclusão."
  (interactive)
  (let ((org-log-done 'time)) (org-todo (if (member (org-get-todo-state) '("DONE")) "TODO" "DONE")))
  (studium-refresh-deadlines))
(declare-function org-get-todo-state "org" ())

(defconst studium--date-regexp "<\\([0-9]\\{4\\}-[0-9][0-9]-[0-9][0-9]\\)[^>\n]*>")

(defun studium-insert-date (text)
  "Escreve a data descrita em TEXT, ou troca a que está na linha.
Aceita 30/06, sexta, +10d."
  (interactive "sData (30/06, sexta, +10d): ")
  (let ((stamp (studium--call "__data" text)))
    (save-excursion
      (beginning-of-line)
      (if (re-search-forward studium--date-regexp (line-end-position) t)
          (replace-match stamp t t)
        (setq text nil)))
    (unless text (insert stamp)))
  (studium-refresh-deadlines))

;;;; Prazos ao lado das datas

(defface studium-deadline '((t :inherit shadow :slant italic)) "Quanto falta para uma data.")
(defface studium-late '((t :inherit warning :slant italic)) "Data vencida.")

(defun studium--today ()
  "Dia atual, como número absoluto."
  (time-to-days (let ((fixed (getenv "STUDIUM_AGORA")))
                  (if (and fixed (>= (length fixed) 10)) (date-to-time (concat (substring fixed 0 10) "T12:00:00")) (current-time)))))

(defun studium-refresh-deadlines ()
  "Atualiza a indicação de quanto falta ao lado de cada data em aberto."
  (when (derived-mode-p 'org-mode)
    (remove-overlays (point-min) (point-max) 'studium t)
    (when studium-show-deadlines
      (save-excursion
        (save-match-data
          (goto-char (point-min))
          (let ((today (studium--today)) (open t))
            (while (re-search-forward (concat "^\\(\\*+\\) \\(DONE\\)?\\|" studium--date-regexp) nil t)
              (if (match-beginning 1)
                  (setq open (not (match-beginning 2)))
                (when open
                  (let* ((days (- (time-to-days (date-to-time (concat (match-string 3) "T12:00:00"))) today))
                         (text (cond ((= days 0) "hoje") ((= days 1) "amanhã")
                                     ((> days 0) (format "em %d dias" days))
                                     (t (format "há %d %s" (- days) (if (= days -1) "dia" "dias")))))
                         (overlay (make-overlay (line-beginning-position) (line-end-position))))
                    (overlay-put overlay 'studium t)
                    (overlay-put overlay 'evaporate t)
                    (overlay-put overlay 'after-string
                                 (propertize (concat "  " text) 'face (if (< days 0) 'studium-late 'studium-deadline)))))))))))))

;;;; Diarium

;;;###autoload
(defun studium-diary (&optional title)
  "Abre a página de hoje do diário pessoal, criando-a na primeira vez.
Com TITLE, cria outra entrada do dia: um ensaio, um conto, um poema.
O Diarium fica fora dos projetos: nada dele entra em versões ou exportações."
  (interactive (list (when current-prefix-arg (read-string "Título da entrada: "))))
  (let* ((answer (if (and title (not (string-empty-p title)))
                     (studium--json "diario" "nova" title)
                   (studium--json "diario" "hoje")))
         (path (alist-get 'caminho answer)))
    (unless path (user-error "Studium: o diário não devolveu o arquivo"))
    (find-file path)))

(defun studium--add-header-line (line)
  "Põe LINE no cabeçalho de palavras-chave do buffer, se ainda não estiver lá."
  (unless (or (null line) (string-empty-p line))
    (save-excursion
      (goto-char (point-min))
      (unless (search-forward line nil t)
        (goto-char (point-min))
        (while (looking-at "^#\\+[A-Za-z_]+:") (forward-line 1))
        (insert line "\n")))))

(defun studium--insert-diary-material ()
  "Insere no ponto uma referência ou nota de um projeto, numa entrada do diário."
  (let* ((type (completing-read "Materiais dos projetos: " '("referência" "citação" "notas") nil t))
         (items (seq-filter (lambda (item)
                              (let ((kind (alist-get 'tipo item)))
                                (cond ((equal type "notas") (not (member kind '("referência" "citação"))))
                                      (t (equal kind type)))))
                            (studium--json "diario" "materiais")))
         (choices (mapcar (lambda (item)
                            (cons (format "%s  %s — %s" (alist-get 'projeto item) (alist-get 'titulo item)
                                          (alist-get 'detalhe item))
                                  item))
                          items)))
    (unless choices (user-error "Nenhum material deste tipo nos projetos"))
    (let ((item (cdr (assoc (completing-read "Inserir: " choices nil t) choices))))
      (atomic-change-group
        (insert (alist-get 'insercao item))
        (studium--add-header-line (alist-get 'bibliografia item))))))

(defun studium-take-to-project (project &optional start end)
  "Leva a entrada do diário, ou as linhas da região, a uma nota de PROJECT.
A nota nasce privada no Notae do projeto e passa a ter as versões dele.
Com o vínculo, que se pergunta antes, a nota guarda a entrada de onde veio
e a entrada ganha no cabeçalho a linha #+STUDIUM_LEVADO com a nota que fez.
O buffer é gravado antes, porque o Studium lê o arquivo em disco."
  (interactive
   (progn
     (unless studium-diary (user-error "Studium: isto não é uma entrada do Diarium"))
     (list (completing-read "Levar ao projeto: "
                            (mapcar (lambda (p) (alist-get 'id p)) (studium--json "projeto" "lista"))
                            nil t)
           (when (use-region-p) (region-beginning))
           (when (use-region-p) (region-end)))))
  (unless studium-diary (user-error "Studium: isto não é uma entrada do Diarium"))
  ;; O trecho passa a ser do projeto; o vínculo com a entrada só quando se diz que sim.
  (let ((link (y-or-n-p (format "O trecho vira uma nota privada de %s, com as versões e as cópias do projeto. Guardar o vínculo com a entrada? "
                                project))))
  (when (buffer-modified-p) (save-buffer))
  (let* ((entry (file-relative-name (file-truename buffer-file-name)
                                    (expand-file-name "Diarium" studium-root)))
         (last (and start (if (and (> end start) (eq (char-before end) ?\n)) (1- end) end)))
         (span (and start (format "%d-%d" (line-number-at-pos start) (line-number-at-pos last))))
         (answer (apply #'studium--json "diario" "leva" entry project "--confirmar"
                        (append (and link (list "--vinculo")) (and span (list "--linhas" span))))))
    (deactivate-mark)
    (revert-buffer :ignore-auto :noconfirm :preserve-modes)
    (message "Studium: levado para %s, em %s" project (alist-get 'arquivo answer)))))

;;;; Biblioteca de redação

(defun studium--dictionary-path ()
  (let ((path (and buffer-file-name (file-relative-name buffer-file-name (studium-directory)))))
    (and path (string-match-p "\\`Scriptorium/[^/]+\\.org\\'" path) path)))

(defun studium--dictionary (query &rest options)
  (studium--require-project)
  (let* ((path (studium--dictionary-path))
         (answer (apply #'studium--json "scriptorium" "dicionario" query "--api" "1" "--limite" "40000"
                        (append options (when path (list "--arquivo" path))))))
    (unless (equal (alist-get 'api answer) 1) (user-error "Studium: API incompatível"))
    (unless (alist-get 'completo answer) (message "Studium: catálogo parcial; refine a consulta"))
    (alist-get 'itens answer)))

(defun studium--dictionary-choose (query)
  (let* ((items (studium--dictionary query "--todos"))
         (choices (mapcar (lambda (item)
                            (cons (format "%s | %s | %s | %s | %s:%s"
                                          (alist-get 'id item) (alist-get 'titulo item)
                                          (alist-get 'autor item) (alist-get 'estado item)
                                          (alist-get 'arquivo item) (alist-get 'linha item)) item))
                          items)))
    (unless choices (user-error "Nenhum material localizado"))
    (cdr (assoc (completing-read "Material: " choices nil t) choices))))

(defun studium--dictionary-input (input &rest args)
  ;; No write or revert of the current buffer.
  (let ((extra (list "-p" studium-project "--root" studium-root))
        (binary (studium--binary))
        (coding-system-for-read 'utf-8)
        (coding-system-for-write 'utf-8))
    (with-temp-buffer
      (insert input)
      (let ((status (apply #'call-process-region (point-min) (point-max) binary t t nil
                           (append '("scriptorium" "dicionario") args '("--api" "1" "--json") extra))))
        (unless (eq status 0) (user-error "%s" (string-trim (buffer-string))))
        (let ((answer (json-parse-string (buffer-string) :object-type 'alist :array-type 'list
                                         :null-object nil :false-object nil)))
          (unless (equal (alist-get 'api answer) 1) (user-error "Studium: API incompatível"))
          answer)))))

(defun studium--insert-dictionary-item (item &optional locator)
  (unless (alist-get 'inserivel item) (user-error "%s" (alist-get 'estado item)))
  (let ((id (alist-get 'id item))
        (insertion (alist-get 'insercao item)))
    (when (and (string-prefix-p "rodape-local:" id)
               (not (equal (studium--dictionary-path) (alist-get 'arquivo item))))
      (user-error "Rodapé pertence a outro texto"))
    (when (and (string-prefix-p "transclusao:" id)
               (equal (studium--dictionary-path) (alist-get 'arquivo item)))
      (user-error "Transclusão do próprio texto"))
    (cond
     ((string-prefix-p "rodape:" id)
      (unless (studium--dictionary-path) (user-error "Abra um texto Org do Scriptorium"))
      (let* ((label (read-string "Rótulo do rodapé: "))
             (mark (concat "[fn:" label "]"))
             (excerpt (read-string "Trecho publicável da nota: ")))
        (save-restriction
          (widen)
          (save-excursion
            (goto-char (point-min))
            (when (search-forward mark nil t) (user-error "Rótulo já utilizado")))
          (let ((answer (studium--dictionary-input excerpt "rodape" (substring id 7) label)))
            (atomic-change-group
              (insert (alist-get 'insercao answer))
              (save-excursion (goto-char (point-max)) (insert (alist-get 'definicao answer))))))))
     ((and locator (string-prefix-p "cite:" id))
      (when (string-match-p "[][;@[:cntrl:]]" locator) (user-error "Localizador inválido"))
      (insert (concat "[cite:@" (alist-get 'chave item)
                      (unless (string-empty-p locator) (concat ", " locator)) "]")))
     ((or (not insertion) (string-empty-p insertion)) (user-error "Material sem chamada inserível"))
     (t (atomic-change-group (insert insertion))))))

(defun studium-insert-material (&optional locator)
  "Consulta o dicionário e insere no cursor, sem salvar. C-u pede localizador de citação."
  (interactive "P")
  (cond
   (studium-diary (studium--insert-diary-material))
   (t (studium--require-project)
      (let ((item (studium--dictionary-choose (read-string "Dicionário (chave, título, autor, tipo): "))))
        (studium--insert-dictionary-item
         item (when (and locator (string-prefix-p "cite:" (alist-get 'id item)))
                (read-string "Localizador (p. 42): ")))))))

(defun studium--dictionary-report (answer)
  (let ((root (studium-directory))
        (buffer (get-buffer-create "*Studium dicionário*")))
    (with-current-buffer buffer
      (require 'compile)
      (let ((inhibit-read-only t))
        (erase-buffer)
        (unless (alist-get 'completo answer) (insert "Consulta parcial.\n"))
        (dolist (item (alist-get 'itens answer))
          (insert (format "%s:%d:%d: %s — %s\n"
                          (expand-file-name (alist-get 'arquivo item) root)
                          (alist-get 'linha item) (alist-get 'coluna item)
                          (alist-get 'id item) (alist-get 'estado item))))
        (when (= (point-min) (point-max)) (insert "Nenhuma ocorrência.\n")))
      (compilation-mode))
    (display-buffer buffer)))

(defun studium-dictionary-usages ()
  "Consulta usos físicos de um identificador nos manuscritos."
  (interactive)
  (let ((id (alist-get 'id (studium--dictionary-choose (read-string "Procurar usos: ")))))
    (studium--dictionary-report (studium--json "scriptorium" "dicionario" "usos" id "--api" "1"))))

(defun studium-dictionary-validate ()
  "Confere as chamadas do buffer, inclusive as alterações ainda não salvas."
  (interactive)
  (let ((path (studium--dictionary-path)))
    (unless path (user-error "Abra um texto Org do Scriptorium"))
    (studium--dictionary-report
     (studium--dictionary-input (save-restriction (widen)
                                    (buffer-substring-no-properties (point-min) (point-max)))
                                "valida" path "--stdin"))))

;;;; Modo

(defvar studium-command-map
  (let ((map (make-sparse-keymap)))
    (define-key map "i" #'studium-go)
    (define-key map "l" #'studium-insert-material)
    (define-key map "u" #'studium-dictionary-usages)
    (define-key map "f" #'studium-dictionary-validate)
    (define-key map "n" #'studium-new-document)
    (define-key map "c" #'studium-quick-capture)
    (define-key map "m" #'studium-memoria-card)
    (define-key map "a" #'studium-schedule)
    (define-key map "A" #'studium-agenda)
    (define-key map "b" #'studium-search)
    (define-key map "v" #'studium-record-version)
    (define-key map "t" #'studium-toggle-done)
    (define-key map "d" #'studium-insert-date)
    (define-key map "D" #'studium-diary)
    (define-key map "L" #'studium-take-to-project)
    (define-key map "s" #'studium-panel)
    map)
  "Comandos do Studium, depois de `studium-prefix'.")

(defvar studium-mode-map (make-sparse-keymap) "Teclas de `studium-mode'.")

(defun studium--after-save ()
  "Atualiza prazos e linha de modo depois de gravar."
  (studium--refresh-record)
  (studium-refresh-deadlines))

;;;###autoload
(define-minor-mode studium-mode
  "Agenda, busca, citações e versões do Studium neste documento."
  :lighter (:eval (studium-mode-line))
  :keymap studium-mode-map
  (if (not studium-mode)
      (progn (remove-hook 'completion-at-point-functions #'studium-complete-citation t)
             (remove-hook 'after-save-hook #'studium--after-save t)
             (remove-hook 'kill-buffer-hook #'studium--cancel-record t)
             (studium--cancel-record)
             (setq studium--record nil)
             (remove-overlays (point-min) (point-max) 'studium t))
    (define-key studium-mode-map (kbd studium-prefix) studium-command-map)
    (add-hook 'after-save-hook #'studium--after-save nil t)
    (add-hook 'kill-buffer-hook #'studium--cancel-record nil t)
    (studium--refresh-record)
    (unless studium-keep-backups
      ;; No copy of the text beside it, nor a persistent undo history outside the workspace.
      (setq-local backup-inhibited t)
      (setq-local undo-tree-auto-save-history nil))
    (when (and (derived-mode-p 'org-mode) (not studium-diary))
      (setq-local org-log-done 'time)
      (setq-local org-cite-global-bibliography
                  (list (expand-file-name "Bibliotheca/referencias.bib" (studium-directory))))
      (add-hook 'completion-at-point-functions #'studium-complete-citation nil t)
      (studium-refresh-deadlines))))

(defun studium-complete-citation ()
  "Completa chaves e objetos no contexto Org, consultando apenas a categoria necessária."
  (when (and studium-project (not studium-diary))
    (let* ((end (point))
           (before (buffer-substring-no-properties (line-beginning-position) end))
           (context (cond
                     ((string-match "\\[cite[^]\n]*@\\([A-Za-z0-9_:.-]*\\)\\'" before) "chaves")
                     ((string-match "\\[\\[\\(\\(?:fig\\|tab\\|eq\\|cod\\):[A-Za-z0-9_:.-]*\\)\\'" before) "Objetos")
                     ((string-match "\\[\\[\\(gls:[A-Za-z0-9_:.-]*\\)\\'" before) "Glossário"))))
      (when context
        (let* ((prefix (match-string 1 before))
               (start (- end (length prefix)))
               (items (studium--dictionary prefix "--tipo" context))
               (choices (mapcar (lambda (i)
                                  (cons (if (equal context "Glossário")
                                            (concat "gls:" (alist-get 'chave i))
                                          (alist-get 'chave i)) i)) items)))
          (list start end (mapcar #'car choices)
                :exclusive 'no
                :annotation-function
                (lambda (key)
                  (let ((i (cdr (assoc key choices))))
                    (format "  %s  %s" (alist-get 'ano i) (alist-get 'titulo i))))))))))

;;;###autoload
(defun studium-maybe-enable ()
  "Liga `studium-mode' quando o arquivo pertence a um projeto ou ao Diarium."
  (if-let ((found (and buffer-file-name
                       (string-match-p "\\.\\(org\\|bib\\|md\\|txt\\)\\'" buffer-file-name)
                       (studium--locate (file-truename buffer-file-name)))))
      (progn (setq studium-root (car found) studium-project (cdr found))
             (studium-mode 1))
    (when-let ((root (and buffer-file-name (studium--locate-diary (file-truename buffer-file-name)))))
      ;; The diary of the person: no project, no version, and the bibliographies its own header names.
      (setq studium-root root studium-diary t)
      (studium-mode 1))))

;;;###autoload
(define-minor-mode global-studium-mode
  "Reconhece automaticamente os documentos dos projetos do Studium."
  :global t
  (if global-studium-mode
      (progn (add-hook 'find-file-hook #'studium-maybe-enable)
             (dolist (buffer (buffer-list)) (with-current-buffer buffer (studium-maybe-enable))))
    (remove-hook 'find-file-hook #'studium-maybe-enable)))

(defun studium--start ()
  "Prepara o Emacs aberto pelo painel."
  (when (and studium-use-theme (null custom-enabled-themes)
             (not (string-empty-p (or (getenv "STUDIUM_PROJETO") ""))))
    (load-theme 'studium t)))

(add-to-list 'custom-theme-load-path (file-name-directory (or load-file-name buffer-file-name default-directory)))
(global-studium-mode 1)
(if after-init-time (studium--start) (add-hook 'after-init-hook #'studium--start))

(provide 'studium)
;;; studium.el ends here
