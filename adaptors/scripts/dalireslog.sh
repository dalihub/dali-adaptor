#!/bin/sh
PATH=/bin:/usr/bin:/sbin:/usr/sbin
# Log resource analyser tool for Dali
# Monitors resource usage of last run Dali app
# Shows memory uploaded to GPU or normal RAM
# Texture atlas usage usually reflects used Font atlases

set -u

#global variables
TERM_W=0       # latest width of terminal window
TERM_H=0       # latest height of terminal window
SEPARATOR_H=5  # 5 lines in info bar
CURPAGE=0      # current page number
MAXFILENO=0    # maximum lines to display from resourcelist
MAXP=0         # number of pages

DLOGTEMPFILE=/tmp/dalidlog.txt
DLOGUTIL=/usr/bin/dlogutil
USING_DLOG=
INPUTFILE=""
US="$(printf '\037')"



#possible states
# ID| Desc                             | Color     | Tags
#---+----------------------------------+-----------+-------
# 0.| loaded in CPU memory             |  [CPU]    | [LOAD]
# 1.| present in both memories         |  [CPUGPU] | [LOAD] [UPLOAD]
# 2.| GPU memory only, buffer discarded|  [GPU]    | [UPLOAD] [DELBUF]
# 3.| loaded but discarded later on    |  [DISC]   | [LOAD] [DELBUF] or [DELBUF] [DELTEXTURE]

#colors for marking resource state
COLOR_CPU=5
COLOR_CPUGPU=1
COLOR_GPU=2
COLOR_DISC=6

COLOR_0=$COLOR_CPU
COLOR_1=$COLOR_CPUGPU
COLOR_2=$COLOR_GPU
COLOR_3=$COLOR_DISC

RECORD_COUNT=0

set_arr() { eval "$1_$2=\$3"; }
get_arr() { eval "$3=\${$1_$2}"; }

ATLASMEM=0
ATLAS_NO=0

CPUMEM=0
GPUMEM=0

#process ID of last running Dali app
PID_G=0

#distinguish texture atlases from framebuffer textures
BITMAP_ID_ATLAS=0
BITMAP_ID_FB_TEXTURE="-"

###################################string formatting, command line and error handling
error()
{
  echo "Error: $1"
  cleanup
  exit 1
}

usage()
{
    echo "usage: ./dalireslog.sh [FILE]"
    echo "if FILE isn't specified script will try to use dlogutil"
}

getTermSize()
{
    TERM_W=$(tput cols)
    TERM_H=$(tput lines)

    MAXFILENO=$((TERM_H - SEPARATOR_H - 2)) #leave space for keyboard shortcuts and separator itself
    MAXP=$((RECORD_COUNT / MAXFILENO))

    # don't show empty page if list just fits on screen
    local rmd=0
    rmd=$((RECORD_COUNT % MAXFILENO))
    if [ "$rmd" -eq 0 ]
    then
        MAXP=$((MAXP - 1))
    fi
}

# print string, notifying user if it doesn't fit in one line. takes one parameter
printString()
{
    awk -v s="$1" -v w="$TERM_W" 'BEGIN { printf "%s", substr(s, 1, w) }'
    if [ "$TERM_W" -lt "${#1}" ]
    then
        tput cub 1;
        tput setab 1; tput smso; printf '%s' '>'; tput el; tput rmso
        return 1
    else
        tput el
        return 0
    fi
}

# print string, clear until end of line, print newline. takes one parameter
printLine()
{
    printString "$1"
    local RET=$?
    printf '\n'
    return $RET
}

parseCmdLine()
{
    if [ $# -lt 1 ]
    then
        # try using dlogutil
        if [ ! -e "$DLOGUTIL" ]
        then
            echo "dlogutil not installed"
            usage
            exit 1
        fi

        INPUTFILE="$DLOGTEMPFILE"
        USING_DLOG=true
    else
        # check if help is requested
        if [ "$1" = '-h' ] || [ "$1" = '--help' ]
        then
            usage
            exit 0
        # try reading from file
        else
            INPUTFILE="$1"
            if [ ! -e "$INPUTFILE" ]
            then
                echo cannot read file "$INPUTFILE"
                usage
                exit 1
            fi
        fi
    fi
}

# print filename or basename or "..." depending on terminal size, takes one parameter
printPath()
{
    if [ -z "$1" ]
    then
        echo "ERROR in printPath";
        cleanup; exit 1
    fi

    FILENAME="$1"
    FBASENAME=$(basename "$FILENAME")
    if [ "${#FILENAME}" -lt "$TERM_W" ]
    then
        printLine "$FILENAME"
    else
        if [ "${#FBASENAME}" -lt "$TERM_W" ]
        then
            printLine "$FBASENAME"
        else
            printLine ...
        fi
    fi
}

###################################memory query functions
getGpuMemUsage()
{
  GPUMEM=0
  local i=0 state="" sz=0
  while [ "$i" -lt "$RECORD_COUNT" ]
  do
    get_arr STATES_G "$i" state
    if [ "$state" = 1 ] || [ "$state" = 2 ]
    then
      get_arr SIZES_G "$i" sz
      GPUMEM=$((GPUMEM + sz))
    fi
    i=$((i + 1))
  done
  return 0
}

getCpuMemUsage()
{
  CPUMEM=0
  local i=0 state="" sz=0
  while [ "$i" -lt "$RECORD_COUNT" ]
  do
    get_arr STATES_G "$i" state
    if [ "$state" = 0 ] || [ "$state" = 1 ]
    then
      get_arr SIZES_G "$i" sz
      CPUMEM=$((CPUMEM + sz))
    fi
    i=$((i + 1))
  done
  return 0
}

getAtlasNumber()
{
  ATLAS_NO=0
  local i=0 bitmap="" state=""
  while [ "$i" -lt "$RECORD_COUNT" ]
  do
    get_arr BITMAPS_G "$i" bitmap
    get_arr STATES_G "$i" state
    if [ "$bitmap" = 0 ] && [ "$state" = 2 ]
    then
      ATLAS_NO=$((ATLAS_NO + 1))
    fi
    i=$((i + 1))
  done
  return 0
}

getAtlasMemUsage()
{
  ATLASMEM=0
  local i=0 bitmap="" state="" sz=0
  while [ "$i" -lt "$RECORD_COUNT" ]
  do
    get_arr BITMAPS_G "$i" bitmap
    get_arr STATES_G "$i" state
    if [ "$bitmap" = 0 ] && [ "$state" = 2 ]
    then
      get_arr SIZES_G "$i" sz
      ATLASMEM=$((ATLASMEM + sz))
    fi
    i=$((i + 1))
  done
  return 0
}

##################################global arrays manipulation
#adds record to resource list
#params: filename, bitmap, texture, state, size, size detail
addRecord()
{
  if [ $# -ne 6 ]
  then
    error "addRecord - number of arguments is $#"
  fi
  set_arr FILENAMES_G "$RECORD_COUNT" "$1"
  set_arr BITMAPS_G "$RECORD_COUNT" "$2"
  set_arr TEXTURES_G "$RECORD_COUNT" "$3"
  set_arr STATES_G "$RECORD_COUNT" "$4"
  set_arr SIZES_G "$RECORD_COUNT" "$5"
  set_arr SIZE_DETAILS_G "$RECORD_COUNT" "$6"
  RECORD_COUNT=$((RECORD_COUNT + 1))
}

#adds image resource to list
#params: filename, bitmap, size, size detail
fileLoaded()
{
  if [ $# -ne 4 ]
  then
    error "fileLoaded"
  fi
  set_arr FILENAMES_G "$RECORD_COUNT" "$1"
  set_arr BITMAPS_G "$RECORD_COUNT" "$2"
  set_arr SIZES_G "$RECORD_COUNT" "$3"
  set_arr SIZE_DETAILS_G "$RECORD_COUNT" "$4"
  set_arr TEXTURES_G "$RECORD_COUNT" "0"
  set_arr STATES_G "$RECORD_COUNT" "0"
  RECORD_COUNT=$((RECORD_COUNT + 1))
}

#params: texture, size, size detail
atlasUploaded()
{
  set_arr FILENAMES_G "$RECORD_COUNT" "-"
  set_arr BITMAPS_G "$RECORD_COUNT" "$BITMAP_ID_ATLAS"
  set_arr TEXTURES_G "$RECORD_COUNT" "$1"
  set_arr STATES_G "$RECORD_COUNT" "2"
  set_arr SIZES_G "$RECORD_COUNT" "$2"
  set_arr SIZE_DETAILS_G "$RECORD_COUNT" "$3"
  RECORD_COUNT=$((RECORD_COUNT + 1))
}

#params: size, size detail
frameBufUploaded()
{
  set_arr FILENAMES_G "$RECORD_COUNT" "$1"
  set_arr BITMAPS_G "$RECORD_COUNT" "$BITMAP_ID_FB_TEXTURE"
  set_arr TEXTURES_G "$RECORD_COUNT" "$2"
  set_arr STATES_G "$RECORD_COUNT" "2"
  set_arr SIZES_G "$RECORD_COUNT" "$3"
  set_arr SIZE_DETAILS_G "$RECORD_COUNT" "$4"
  RECORD_COUNT=$((RECORD_COUNT + 1))
}


##################################log parsing functions
checkLoaded()
{
  local parsed="" tag="" FILENAME="" BITMAP="" SIZE="" SIZE_DETAILS=""
  parsed=$(printf '%s\n' "$1" | awk '
    {
      s = $0
      if (s ~ /DALI.*\[LOAD\].*file .* to Bitmap .* - size [0-9]* bytes /) {
        sub(/^.*DALI.*\[LOAD\].*file /, "", s)
        p1 = index(s, " to Bitmap ")
        fn = substr(s, 1, p1 - 1)
        s = substr(s, p1 + 11)
        p2 = index(s, " - size ")
        bm = substr(s, 1, p2 - 1)
        s = substr(s, p2 + 8)
        p3 = index(s, " bytes ")
        sz = substr(s, 1, p3 - 1)
        dt = substr(s, p3 + 7)
        printf "OK\037%s\037%s\037%s\037%s\n", fn, bm, sz, dt
      }
    }
  ')
  IFS="$US" read -r tag FILENAME BITMAP SIZE SIZE_DETAILS <<__EOF__
$parsed
__EOF__
  if [ "$tag" = "OK" ]
  then
    local found=0

    #check if file was loaded before with same size
    local i=0 filenameIter="" szIter="" dtIter="" stIter=""
    while [ "$i" -lt "$RECORD_COUNT" ]
    do
      get_arr FILENAMES_G "$i" filenameIter
      if [ "$filenameIter" = "$FILENAME" ]
      then
        get_arr SIZES_G "$i" szIter
        get_arr SIZE_DETAILS_G "$i" dtIter
        if [ "$szIter" = "$SIZE" ] && [ "$dtIter" = "$SIZE_DETAILS" ]
        then
          found=1
          get_arr STATES_G "$i" stIter
          case "$stIter" in
            0) #CPU
              set_arr BITMAPS_G "$i" "$BITMAP"
              ;;
            1) #CPUGPU
              set_arr BITMAPS_G "$i" "$BITMAP"
              ;;
            2) #GPU
              set_arr STATES_G "$i" "1" #GPU->CPUGPU  loaded into memory again
              set_arr BITMAPS_G "$i" "$BITMAP"
              ;;
            3) #DISC
              #previously discarded, load again
              set_arr STATES_G "$i" "0"
              set_arr BITMAPS_G "$i" "$BITMAP"
              ;;
            *)
              error "checkLoaded - unknown state"
              ;;
          esac
        else
          #filename is same, but its loaded in different size
          :
        fi
      fi
      i=$((i + 1))
    done

    if [ "$found" -ne 1 ]
    then
      fileLoaded "$FILENAME" "$BITMAP" "$SIZE" "$SIZE_DETAILS"
    fi

    return 0
  else
    error "checkLoaded"
  fi
}

checkUploaded()
{
  local parsed="" tag="" f1="" f2="" f3="" f4=""
  parsed=$(printf '%s\n' "$1" | awk '
    {
      s = $0
      if (s ~ /DALI.*\[UPLOAD\].*Bitmap .* to Texture .* - size [0-9]* bytes /) {
        sub(/^.*DALI.*\[UPLOAD\].*Bitmap /, "", s)
        p1 = index(s, " to Texture ")
        bm = substr(s, 1, p1 - 1)
        s = substr(s, p1 + 12)
        p2 = index(s, " - size ")
        tx = substr(s, 1, p2 - 1)
        s = substr(s, p2 + 8)
        p3 = index(s, " bytes ")
        sz = substr(s, 1, p3 - 1)
        dt = substr(s, p3 + 7)
        printf "BITMAP\037%s\037%s\037%s\037%s\n", bm, tx, sz, dt
      } else if (s ~ /DALI.*\[UPLOAD\].*FrameBufferTexture .* GL Texture .* - size [0-9]* bytes /) {
        sub(/^.*DALI.*\[UPLOAD\].*FrameBufferTexture /, "", s)
        p1 = index(s, " GL Texture ")
        fb = substr(s, 1, p1 - 1)
        s = substr(s, p1 + 12)
        p2 = index(s, " - size ")
        tx = substr(s, 1, p2 - 1)
        s = substr(s, p2 + 8)
        p3 = index(s, " bytes ")
        sz = substr(s, 1, p3 - 1)
        dt = substr(s, p3 + 7)
        printf "FB\037%s\037%s\037%s\037%s\n", fb, tx, sz, dt
      }
    }
  ')
  IFS="$US" read -r tag f1 f2 f3 f4 <<__EOF__
$parsed
__EOF__

  if [ "$tag" = "BITMAP" ]
  then
    local BITMAP="$f1"
    local TEXTURE="$f2"
    local SIZE="$f3"
    local SIZE_DETAILS="$f4"

    local i=0
    local lastIdx=-1
    local bitmap=""

    case "$BITMAP" in
      *"(nil)"*)
        atlasUploaded "$TEXTURE" "$SIZE" "$SIZE_DETAILS"
        return 0
        ;;
      *)
        #not a texture atlas
        if [ "$RECORD_COUNT" -ne "$BITMAP_ID_ATLAS" ]
        then
          while [ "$i" -lt "$RECORD_COUNT" ]
          do
            get_arr BITMAPS_G "$i" bitmap
            if [ "$bitmap" = "$BITMAP" ]
            then
              lastIdx=$i
            fi
            i=$((i + 1))
          done
        fi
        ;;
    esac

    if [ "$lastIdx" != -1 ]
    then
      #Bitmap found
      local txLast="" stLast="" fnLast=""
      get_arr TEXTURES_G "$lastIdx" txLast
      get_arr STATES_G "$lastIdx" stLast
      get_arr FILENAMES_G "$lastIdx" fnLast
      if [ "$txLast" = 0 ] && [ "$stLast" = 0 ]
      then
        #File loaded in memory -> upload to GPU
        set_arr TEXTURES_G "$lastIdx" "$TEXTURE"
        set_arr STATES_G "$lastIdx" "1"
      elif [ "$fnLast" = "-" ] && [ "$stLast" = 1 ]
      then
        #BufferImage already in memory and GPU mem. -> updated
        set_arr SIZES_G "$lastIdx" "$SIZE"
        set_arr SIZE_DETAILS_G "$lastIdx" "$SIZE_DETAILS"
      else
        #bitmap uploaded to new texture
        addRecord "$fnLast" "$BITMAP" "$TEXTURE" 1 "$SIZE" "$SIZE_DETAILS"
      fi
    else
      #bitmapImage - not loaded from file
      #newly added
      addRecord "-" "$BITMAP" "$TEXTURE" 1 "$SIZE" "$SIZE_DETAILS"
    fi
    return 0
  elif [ "$tag" = "FB" ]
  then
    frameBufUploaded "$f1" "$f2" "$f3" "$f4"
    return 0
  else
    echo "$1"
    error "checkUploaded"
  fi
}

checkDeletedBuf()
{
  local parsed="" tag="" BITMAP=""
  parsed=$(printf '%s\n' "$1" | awk '
    {
      s = $0
      if (s ~ /DALI.*\[DELBUF\].*Bitmap .* - .*size /) {
        sub(/^.*DALI.*\[DELBUF\].*Bitmap /, "", s)
        sub(/ - .*size .*$/, "", s)
        printf "OK\037%s\n", s
      }
    }
  ')
  IFS="$US" read -r tag BITMAP <<__EOF__
$parsed
__EOF__

  if [ "$tag" = "OK" ]
  then
    local i=0 bitmap="" st=""

    while [ "$i" -lt "$RECORD_COUNT" ]
    do
      get_arr BITMAPS_G "$i" bitmap
      if [ "$bitmap" = "$BITMAP" ]
      then
        get_arr STATES_G "$i" st
        case "$st" in
        0)
            set_arr STATES_G "$i" "3" #CPU->DISC
            ;;
        1)
            set_arr STATES_G "$i" "2" #CPUGPU->GPU
            ;;
        2)
            #GPU->?
            #probably previously freed bitmap buffer but memory is reused since
            ;;
        3)
            #DISC->?
            #probably previously freed but memory is reused since
            ;;
        *)
            error "checkDeletedBuf - unkown state"
            ;;
        esac
      fi
      i=$((i + 1))
    done

    return 0
  else
    echo "$1"
    error "checkDeletedBuf"
  fi
}

checkDeletedTexture()
{
  local parsed="" tag="" TEXTURE=""
  parsed=$(printf '%s\n' "$1" | awk '
    {
      s = $0
      if (s ~ /DALI.*\[DELTEXTURE\].*Texture .* - size /) {
        sub(/^.*DALI.*\[DELTEXTURE\].*Texture /, "", s)
        p1 = index(s, " - size ")
        tx = substr(s, 1, p1 - 1)
        printf "OK\037%s\n", tx
      }
    }
  ')
  IFS="$US" read -r tag TEXTURE <<__EOF__
$parsed
__EOF__

  if [ "$tag" = "OK" ]
  then
    local i=0
    local lastIdx=-1
    local texture="" st=""

    while [ "$i" -lt "$RECORD_COUNT" ]
    do
      get_arr TEXTURES_G "$i" texture
      if [ "$texture" = "$TEXTURE" ]
      then
        lastIdx=$i
      fi
      i=$((i + 1))
    done

    if [ "$lastIdx" != -1 ]
    then
      get_arr STATES_G "$lastIdx" st
      case "$st" in
      0)
          #CPU->?
          echo "$1"
          error "checkDeletedTexture - state CPU"
          ;;
      1)
          set_arr STATES_G "$lastIdx" "0" #CPUGPU->CPU
          ;;
      2)
          set_arr STATES_G "$lastIdx" "3" #GPU->DISC
          ;;
      3)
          #DISC->?
          echo "$1"
          error "checkDeletedTexture - state DISC"
          ;;
      *)
          error "checkDeletedTexture - unkown state"
          ;;
      esac
    else
      echo "$1"
      error "checkDeletedTexture - texture not uploaded"
    fi
    return 0
  else
    echo "$1"
    error "checkDeletedTexture"
  fi
}

processLine()
{
  local RESCMD=""
  RESCMD=$(printf '%s\n' "$1" | awk '
    {
      s = $0
      if (s ~ /DALI.* \[[^]]*\]/) {
        sub(/^.*DALI.* \[/, "", s)
        p1 = index(s, "]")
        if (p1 > 0) print substr(s, 1, p1 - 1)
      }
    }
  ')
  if [ -n "$RESCMD" ]
  then
    case "$RESCMD" in
    LOAD)
        checkLoaded "$1"
        ;;
    UPLOAD)
        checkUploaded "$1"
        ;;
    DELBUF)
        checkDeletedBuf "$1"
        ;;
    DELTEXTURE)
        checkDeletedTexture "$1"
        ;;
    INIT)
        ;;
    FIN)
        return 1 #end of last log session
        ;;
    *)
        error "Unkown command $RESCMD"
        ;;
    esac
  fi
  return 0
}

parseFile()
{
  if [ -z "$1" ]
  then
    echo "ERROR in parseFile";
    cleanup; exit 1
  fi

  #return if file does not contain dali resource log
  if ! grep -q -m 1 -E "DALI.*\[INIT\]" "$1"
  then
    return 1
  fi

  #find last resource log session
  local LOGBUFFER="" line=""
  LOGBUFFER=$(sed -n 'H; /DALI.*\[INIT\]/h; ${g;p;}' "$1")

  if [ -n "$LOGBUFFER" ]
  then
    while read -r line
    do
      #show PID of last process
      PID_G=$(echo "$line" | sed 's/[^0-9]*\([0-9]*\).*/\1/')
      if [ ! -z "$PID_G" ]
      then
        break
      fi
    done <<__EOF__
$LOGBUFFER
__EOF__

    while read -r line
    do
      if ! processLine "$line" #stop parsing at the end of last session
      then
        break
      fi
    done <<__EOF__
$LOGBUFFER
__EOF__
  fi
}

##################################draw and main functions
redraw()
{
  tput cup 0 0 #move cursor to top left

  # print info (4 lines)
  tput bold
  printLine "PID: $PID_G"
  printLine "MEM 3D: $GPUMEM"
  printLine "MEM Atlas: $ATLASMEM";
  printLine "MEM CPU: $CPUMEM"
  printLine "Number of atlases: $ATLAS_NO";
  tput sgr0

  # separator bar (colored bar with (actual/number of files) count)
  tput cup $SEPARATOR_H 0
  local PAGEIND="$((CURPAGE + 1))/$((MAXP + 1))"
  local FILL_W=0
  FILL_W=$((TERM_W - ${#PAGEIND}))
  tput setab 4; printf '%s%*s\n' "$PAGEIND" "$FILL_W" ""; tput sgr0

  # print filenames
  local count=0
  local index=0
  index=$((CURPAGE * MAXFILENO))

  filecount=$RECORD_COUNT

  tput setaf 252

  local stIdx="" color_val="" fnIdx="" szIdx="" dtIdx=""
  while [ "$count" -lt "$MAXFILENO" ]
  do
    if [ "$index" -lt "$filecount" ]
    then
      get_arr STATES_G "$index" stIdx
      eval "color_val=\${COLOR_${stIdx}}"
      tput setab "$color_val"
      get_arr FILENAMES_G "$index" fnIdx
      get_arr SIZES_G "$index" szIdx
      get_arr SIZE_DETAILS_G "$index" dtIdx
      printLine "$fnIdx $szIdx $dtIdx"
    else
      tput sgr0
      printLine "" #clear remaining lines to fill screen
    fi
    count=$((count + 1))
    index=$((index + 1))
  done

  # print keyboard shortcuts
  tput setab 4; tput bold
  printString "  |  n: next page  |  p: previous page  |  ^C: exit  |  Resource state: "
  # print color codes
  if [ "$TERM_W" -gt 100 ]
  then
    tput setab "$COLOR_0"
    printf '%s' " CPU "
    tput setab "$COLOR_1"
    printf '%s' " CPUGPU "
    tput setab "$COLOR_2"
    printf '%s' " GPU "
    tput setab "$COLOR_3"
    printf '%s' " DISCARDED "
  fi

  tput sgr0
}

readInput()
{
    local key=""
    if [ -t 0 ]
    then
        local old_tty=""
        old_tty=$(stty -g 2>/dev/null || true)
        if [ -n "$old_tty" ]
        then
            stty -icanon -echo min 0 time 3 2>/dev/null || true
            key=$(dd bs=1 count=1 2>/dev/null || true)
            stty "$old_tty" 2>/dev/null || true
        else
            sleep 0.3
        fi
    else
        sleep 0.3
    fi

    case "$key" in
        'p')
            if [ "$CURPAGE" -ne 0 ]
            then
              CURPAGE=$((CURPAGE - 1))
            fi
            ;;
        'n')
            if [ "$CURPAGE" -lt "$MAXP" ]
            then
              CURPAGE=$((CURPAGE + 1))
            fi
            ;;
    esac
}

initVars()
{
  RECORD_COUNT=0
}

cleanup()
{
  tput cup 9999 0 #go to bottom of screen
  tput cnorm #show cursor
  tput sgr0
  if [ -f "$DLOGTEMPFILE" ]
  then
    rm "$DLOGTEMPFILE"
  fi
}

update()
{
  initVars
  if [ -n "$USING_DLOG" ]
  then
    if [ -f "$DLOGTEMPFILE" ]
    then
      rm "$DLOGTEMPFILE"
    fi
    "$DLOGUTIL" DALI:I -d -f "$DLOGTEMPFILE" 2>/dev/null
  fi

  if [ ! -e "$INPUTFILE" ]
  then
    return 1
  fi

  parseFile "$INPUTFILE"

  if [ $? -gt 0 ] || [ "$RECORD_COUNT" -lt 1 ]
  then
    return 1
  fi

  getCpuMemUsage
  getGpuMemUsage
  getAtlasMemUsage
  getAtlasNumber

  getTermSize
  readInput
  redraw
}

main()
{
  parseCmdLine "$@"

  if [ -z "$INPUTFILE" ]
  then
    echo No input file specified;
    cleanup
    exit 1
  fi

  tput civis #hide cursor
  tput clear #clear screen

  echo "waiting for log..."

  while [ 1 ]
  do
    update
#    sleep 0.3  # we are now reading input for 0.3
  done

  cleanup
}

trap "cleanup; exit 0" INT TERM  #reset terminal when ^C is pressed
# trap "getTermSize" SIGWINCH            #handle window resize

main "$@"
